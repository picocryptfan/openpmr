/* The receive audio (stream 5, AUDIO format 2, cap bit 8; docs/protocol.md): starts on a press (browsers play
 * nothing before one), its own volume and mute on a GainNode, the frames handed to the worklet (rxaudio-worklet.js).
 * The radio's own speaker and volume are untouched. No outside code. */
(function (root) {
  'use strict';
  const O = typeof module !== 'undefined' && module.exports ? require('./oproto.js') : root.Oproto;
  const FORMAT = 2;
  const NO_SOUND = 'No sound on this link. It needs the USB cable (Bluetooth is too slow) and a radio whose firmware sends it.';
  const NO_SOUND_HOME = 'No sound from the radio at home. It has to be on a USB cable there (Bluetooth is too slow), with firmware that sends sound, and the app at home must be as new as this one.';
  const PAUSED = 'Paused while the radio is backed up. It goes on by itself.';
  const PLAYING = 'Playing what the radio hears.';
  const SILENT = 'The sound stopped here: the browser or the computer took it away. Press Stop, then Play.';
  const none = session => (session && session.t && session.t.far ? NO_SOUND_HOME : NO_SOUND);
  const pcm16 = bytes => {          // little-endian 16-bit to -1..1
    const n = bytes.length >> 1, out = new Float32Array(n);
    for (let i = 0; i < n; i++) { const v = bytes[2 * i] | bytes[2 * i + 1] << 8; out[i] = (v & 0x8000 ? v - 0x10000 : v) / 32768; }
    return out;
  };
  const gainOf = (volume, muted) => muted ? 0 : Math.pow(Math.min(100, Math.max(0, Number(volume) || 0)) / 100, 2);

  // env: { context() -> AudioContext, node(ctx) -> AudioWorkletNode, url }: the browser's, or fakes in the tests
  class Player {
    constructor(env) { this.env = env; this.ctx = null; this.state = 'off'; this.session = null; this.volume = 70; this.muted = false; this.better = false; this.skipped = 0; this.paused = false; this.onstate = null; this.gen = 0; }
    set(state, note) { this.state = state; if (this.onstate) this.onstate(state, note || ''); }
    note() { return this.ctx.state && this.ctx.state !== 'running' ? SILENT : this.paused ? PAUSED : PLAYING; }
    suspend() { if (this.ctx) Promise.resolve(this.ctx.suspend()).catch(() => {}); }   // a closed one refuses
    apply() { if (this.gain) this.gain.gain.setTargetAtTime(gainOf(this.volume, this.muted), this.ctx.currentTime, 0.015); }
    setVolume(v) { this.volume = Math.min(100, Math.max(0, Math.round(Number(v) || 0))); this.apply(); }
    setMuted(m) { this.muted = !!m; this.apply(); }
    // call from the press itself: the context is made before the first await. Each Stop, close or new start bumps
    // gen; after every wait a start that is no longer the latest returns without touching the state or the link.
    async start(session) {
      if (this.state !== 'off') return;
      const gen = ++this.gen, live = () => gen === this.gen;
      if (!session || !session.has(O.Cap.AUDIO)) { this.set('off', none(session)); return; }
      if (this.ctx && this.ctx.state === 'closed') this.ctx = this.node = this.gain = null;   // never plays again
      if (!this.ctx) {
        const ctx = this.ctx = this.env.context();
        ctx.onstatechange = () => { if (ctx === this.ctx && this.state === 'on') this.set('on', this.note()); };
      }
      this.set('starting', 'Starting...');
      let asked = false;
      try {
        const resumed = this.ctx.resume();
        if (!this.node) {
          await this.ctx.audioWorklet.addModule(this.env.url);
          if (!live()) return;
          this.node = this.env.node(this.ctx);
          this.gain = this.ctx.createGain();
          this.node.connect(this.gain).connect(this.ctx.destination);
          this.node.port.onmessage = e => { if (e.data && e.data.stats) this.stats = e.data.stats; };
        }
        this.apply();
        await resumed;
        if (!live()) return;
        if (this.session !== session) { this.session = session; session.on('audio', f => this.frame(f)); session.on('subscribed', f => this.told(f)); }
        this.node.port.postMessage({ reset: true });
        asked = true;
        const sub = await session.subscribe(O.Stream.AUDIO, 1, this.better && session.t && session.t.far ? 1 : 0);   // over the line alone
        if (!live()) return;                      // Stop's unsubscribe went after this subscribe: the radio ends off
        if (!sub || !sub.rate) { this.suspend(); this.set('off', none(session)); return; }
        this.paused = false;
        this.set('on', this.note());
      } catch (e) {
        if (!live()) return;
        this.suspend();
        this.set('off', e.message);
        if (asked) await this.hush(session);      // no answer: the radio may have taken it and send on
      }
    }
    // now: ahead of every request that waits, for a start the radio has answered; else behind that start, in its turn
    async hush(session, now) { if (session && session.connected) { try { await session.subscribe(O.Stream.AUDIO, 0, 0, !!now); } catch (e) { /* the link closed */ } } }
    frame(f) {
      if (this.state !== 'on' || !this.node) return;
      if (this.paused) { this.paused = false; this.set('on', this.note()); }   // the push that it goes on can miss this page
      if (f.format !== FORMAT) { this.skipped++; return; }
      const pcm = pcm16(f.samples);
      this.node.port.postMessage({ counter: f.counter, pcm }, [pcm.buffer]);
    }
    // SUBSCRIBED pushed by the radio: a flash backup pauses the stream (rate 0), then it goes on (rate 50)
    told(f) { if (this.state === 'on' && f.stream === O.Stream.AUDIO) { this.paused = !f.rate; this.set('on', this.note()); } }
    async stop(session) {
      if (this.state === 'off') return;
      const answered = this.state === 'on';
      this.gen++;
      this.set('off', '');
      if (this.node) this.node.port.postMessage({ reset: true });
      this.suspend();
      await this.hush(session, answered);
    }
    closed() {
      this.gen++;
      if (this.state !== 'off') {
        this.set('off', '');
        if (this.node) this.node.port.postMessage({ reset: true });   // or what is left plays first at the next Play
        this.suspend();
      }
      this.session = null;
    }
  }
  const api = { FORMAT, NO_SOUND, NO_SOUND_HOME, none, PAUSED, PLAYING, SILENT, pcm16, gainOf, Player };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.OprotoRxAudio = api;
})(typeof window !== 'undefined' ? window : globalThis);
