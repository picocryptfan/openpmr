/* nav-stop: the one stop (docs/app-dashboard.md § 1, docs/app-nav-design.md § 6 job 5). Every way the page sends (PTT
 * held, FT8 or FT4, JS8, the CW queue, Olivia, the RTTY and PSK box, NBEMS, SSTV, WSPR beacons) reports its start and end here, and
 * hands over its own stop. The bar's transmit button reads from here: idle "Hold to transmit"; while anything sends it
 * fills red and names the source ("Sending FT8. Stop"), and a click or Esc calls the stop of every source that sends.
 * Two more show here: the radio's tuner tuning (TUNER_STATE state 2), whoever started it, stoppable on a radio that
 * takes TUNER_CTL (tuner-ui.js hands its stop over then, and only then); and the radio keyed by something other than
 * this page ('remote': TX_STATE with none of the page's sources on). Its stop is every stop any link may send (link.js
 * stopAny); it goes with every one stop while the radio is keyed, and just after a key that may have started A-CALL. It
 * can't end the radio's own PTT: a radio still keyed after it is said to be so.
 * No send ends silently: every end the stop did not ask for (the radio ending a run, a refusal, a lost link) leaves a
 * line saying which source ended, for the reason line beside the button.
 * A stop is "Stopped" only once the source itself reports its send ended (the radio's FT8_TX, JS8_TX or SSTV_TX, or the
 * page's own queue emptied); a stop sent but not yet confirmed says so, and after CONFIRM_MS says it was not confirmed.
 * Each source's stop returns true when it sent its stop (or a promise of that), anything else is a failed stop.
 * stop-takes-back: a start counts from the press, not from the radio's answer. link() gives the page's session; a start
 * still waiting in its queue is taken back by the stop and never sent, one on the wire gets its source's stop. */
(function (root) {
  'use strict';
  const NAMES = { ptt: 'PTT', ft8: 'FT8', ft4: 'FT4', js8: 'JS8', cw: 'CW', olivia: 'Olivia', hell: 'Hellschreiber', text: 'RTTY or PSK', nbems: 'NBEMS',
    sstv: 'SSTV', wspr: 'WSPR beacons', sweep: 'the SWR sweep', tune: 'the tune', remote: 'keyed elsewhere', beacon: 'the beacon',
    vox: 'VOX', kiss: 'KISS TNC', rts: 'PTT by USB RTS', key: 'the key press' };
  const NO_STOP = new Set(['beacon', 'vox', 'kiss', 'rts', 'key']);   // settings and keys: never on by name, 'remote' stops what they key
  const names = ids => ids.map(i => (i === 'remote' ? 'the radio' : NAMES[i])).join(', ');
  const askedName = id => (id === 'ft8' ? 'FT8 or FT4' : NAMES[id]);   // FT8_SEND goes for both
  const QUIET_MS = 1000;   // TX_STATE this soon after the page's own send ended is its tail, not another sender
  // #276 review item 4: these read off once the radio holds all their text, while it still keys it out. An end they
  // report while the radio is keyed (TX_STATE) waits for the radio to unkey, so the button stays their stop.
  const TAIL = new Set(['olivia', 'hell', 'text', 'nbems']);
  const CONFIRM_MS = 3000;   // a stop the source has not confirmed by then is said to be not confirmed

  class Hub {
    // opts.timer: setTimeout or a stand-in (null: none; expire() is then called by hand)
    constructor(opts) {
      this.on = new Map(); this.stops = new Map(); this.seq = 0; this.endedAt = -Infinity; this.said = ''; this.fns = [];
      this.asked = new Map();   // id -> when its stop was sent, until the source confirms it
      this.dropped = new Set();   // stops the link closed on before a confirmation: their end says nothing more
      this.held = new Set(); this.radioKeyed = false;   // TAIL ends that wait for the radio to unkey
      this.link = null;   // () => the page's session (link.js), for the starts not known to have ended
      this.early = new Set();   // stops sent for a start the radio had not answered: not on yet, still to be confirmed
      this.timer = opts && 'timer' in opts ? opts.timer : typeof setTimeout === 'function' ? (fn, ms) => setTimeout(fn, ms) : null;   // called as the page's own: a browser refuses it as the hub's
    }
    // a sender hands over its stop once: fn() ends its send (sends the radio's stop, clears its queue)
    source(id, fn) { if (!(id in NAMES) || NO_STOP.has(id)) throw new Error('no such source: ' + id); this.stops.set(id, fn); return this; }
    // the link that took this source's stop closed: it has none until another hands one over (the tune's)
    noSource(id) { this.stops.delete(id); return this; }
    // a send reported at its press that the radio never started (refused): gone with nothing said, its sender says why
    drop(id) {
      this.asked.delete(id); this.held.delete(id); this.dropped.delete(id);
      if (this.on.delete(id)) this.fns.forEach(f => f(this));
    }
    // new text joined a source whose stop is not confirmed yet: the radio's end of the old text can't be told from the
    // new one's, so the stop is no longer waited for
    again(id) { if (this.asked.delete(id)) { this.early.delete(id); this.said = 'Stop sent to ' + NAMES[id] + '. Sending the new text.'; this.fns.forEach(f => f(this)); } }
    listen(fn) { this.fns.push(fn); return this; }
    // also(fn): run on every one stop, whatever sends (JS8's automatic replies, which key the radio later, go off).
    // fn(ends): ends is true when the page knew of something this stop ends or cancels
    also(fn) { (this.alls = this.alls || []).push(fn); return this; }
    starts() { const s = this.link && this.link(); return (s && s.starts) || []; }
    // the session's starts changed. A start the radio refused, or ended, after its stop went out has nothing left to stop.
    changed(e) {
      // its text has all left the queue and the radio still keys it: its stop stays on the button until the radio unkeys
      if (e && e.ended && !e.refused && !e.stopped && TAIL.has(e.id) && this.radioKeyed && ![...this.on.keys()].some(k => k !== 'remote')) {
        this.held.add(e.id); this.on.set(e.id, { name: NAMES[e.id], seq: ++this.seq }); this.on.delete('remote');
      }
      if (e && e.ended) this.endedAt = Date.now();
      if (e && (e.refused || e.ended) && !this.on.has(e.id)) this.confirmEarly(e.id);
      this.fns.forEach(f => f(this));
    }
    // confirmed once every start its stop followed has ended; one pressed after the Stop is a new send
    confirmEarly(id) {
      if (this.stopping || !this.early.has(id) || this.starts().some(x => x.id === id && x.stopped)) return false;
      this.early.delete(id); this.asked.delete(id);
      this.said = 'Stopped ' + NAMES[id] + '.';
      return true;
    }
    // a sender's state: on while it sends; name overrides the shown name (FT4 on the FT8 panel)
    report(id, on, name, now) {
      if (!(id in NAMES)) throw new Error('no such source: ' + id);
      const was = this.on.get(id);
      if (on) {
        if (this.held.delete(id)) this.asked.delete(id);   // its end had come and waited for the unkey: this is a new send
        if (was && (!name || was.name === name)) return false;
        this.on.set(id, { name: name || (was && was.name) || NAMES[id], seq: was ? was.seq : ++this.seq });
        if (id !== 'remote') this.on.delete('remote');
        this.dropped.delete(id);
      } else {
        if (!was) { if (this.confirmEarly(id)) this.fns.forEach(f => f(this)); return false; }
        if (TAIL.has(id) && this.radioKeyed) { this.held.add(id); return false; }   // on until the radio unkeys
        this.on.delete(id); this.early.delete(id);
        if (id !== 'remote') this.endedAt = now === undefined ? Date.now() : now;
        if (this.asked.delete(id)) this.said = id === 'remote' ? 'Stopped: the radio no longer transmits.' : 'Stopped ' + was.name + '.';   // the source's own end confirms the stop
        else if (this.dropped.delete(id)) { /* lost() said the stop was not confirmed */ }
        else if (!this.stopping && id !== 'ptt' && id !== 'remote') this.said = id === 'tune' ? 'The tune ended.' : 'Sending ' + was.name + ' ended.';
      }
      this.fns.forEach(f => f(this));
      return true;
    }
    // TX_STATE seen: the radio is keyed. With none of the page's own sources on, something else keyed it.
    keyed(now) {
      const t = now === undefined ? Date.now() : now;
      this.radioKeyed = true;
      if ([...this.on.keys()].some(k => k !== 'remote') || this.starts().some(x => x.shown && x.sent)) return false;
      if (t - this.endedAt < QUIET_MS) return false;
      return this.report('remote', true, null, t);
    }
    // the radio unkeyed (or the link closed): a TAIL source's end held for it goes through now
    unkeyed(now) {
      this.radioKeyed = false;
      let changed = false;
      for (const id of [...this.held]) { this.held.delete(id); changed = this.report(id, false, null, now) || changed; }
      return this.report('remote', false, null, now) || changed;
    }
    // the source the button names: the one started last, else a start asked for and not known to have ended
    current() {
      let best = null;
      for (const [id, v] of this.on) if (!best || v.seq > best.seq) best = { id, name: v.name, seq: v.seq };
      const x = this.starts().filter(s => s.shown).pop();
      if (best && !(best.id === 'remote' && x)) return { id: best.id, name: best.name, stoppable: !['tune', 'remote'].includes(best.id) || this.stops.has(best.id) };
      return x ? { id: x.id, name: askedName(x.id), stoppable: true } : null;
    }
    sending() { return this.on.size > 0 || this.starts().some(x => x.shown); }
    label() {
      const c = this.current();
      if (!c) return 'Hold to transmit';
      if (c.id === 'ptt') { const s = this.link && this.link(); return s && s.keep && !s.keep.held ? 'Keyed elsewhere. Stop' : 'Transmitting. Release to stop'; }
      if (c.id === 'tune') return c.stoppable ? 'Tuning. Stop' : 'Tuning. Stop at the radio';
      if (c.id === 'remote') return c.stoppable ? 'Keyed elsewhere. Stop' : 'Keyed elsewhere. Stop there';
      return 'Sending ' + c.name + '. Stop';
    }
    // the one stop: calls the stop of every source that sends. Returns { stopped, sent, cannot, failed } (ids): stopped,
    // the source reported its end at once; sent, its stop went out and the source is still on until it confirms; failed,
    // its stop threw or did not return true, and it stays on. Nothing is shown as stopped that its source has not ended.
    // back: starts taken back from the queue, before anything else, so none can follow the stops.
    stop(now) {
      const t = now === undefined ? Date.now() : now;
      const s = this.link && this.link();
      const safe = f => { try { return f(); } catch (e) { return undefined; } };   // nothing the link throws may skip a stop (Aram, #414)
      const key = !!(s && s.keyJustSent && safe(() => s.keyJustSent()));
      const ends = this.radioKeyed || this.sending() || this.starts().length > 0 || key || !!(s && s.keep && s.keep.held);   // held: PTT asked for
      const out = { stopped: [], sent: [], cannot: [], failed: [] }, back = (s && s.takeBack && safe(() => s.takeBack())) || [];
      if (back.length) out.back = back;
      // the starts on the wire, answered in time or not; stopped: a stop of this press went out after it
      const open = () => this.starts().filter(y => y.sent && !y.apart && !y.stopped);
      this.starts().forEach(y => { y.stopped = false; });
      this.stopping = true;
      try {
        // those that send, then a start on the wire that none of their stops covered (NBEMS's text is one of 'text')
        const ids = [...this.on.keys()];
        for (let n = 0; ; n++) {
          if (n === ids.length) { const x = open().find(y => !ids.includes(y.id)); if (!x) break; ids.push(x.id); }
          const id = ids[n], early = !this.on.has(id);
          const fn = this.stops.get(id);
          if (!fn) { out.cannot.push(id); continue; }
          let r;
          try { r = fn(); } catch (e) { r = false; }
          for (const y of open()) if (y.id === id && safe(() => s.stopStart(y)) && early) r = true;   // its page's stop went by another mode, or had none
          if (r && typeof r.then === 'function') {
            this.asked.set(id, t); out.sent.push(id);
            r.then(ok => this.settle(id, ok === true), () => this.settle(id, false));
          } else if (r !== true) out.failed.push(id);
          else if (this.on.has(id) || early) { this.asked.set(id, t); out.sent.push(id); if (early) this.early.add(id); }
          else out.stopped.push(id);
        }
        const any = this.stops.get('remote');   // what else may key the radio, beside the page's own
        if (any && !ids.includes('remote') && (this.radioKeyed || key)) try { out.any = any() === true; } catch (e) { out.any = false; }
      } finally { this.stopping = false; }
      for (const fn of this.alls || []) try { fn(ends); } catch (e) { /* its own line says why */ }
      this.said = out.failed.join() === 'remote' ? 'No stop went out: stop it at the radio.' : out.failed.length ? 'The stop of ' + names(out.failed) + ' failed: stop it at the radio.'
        : out.cannot.length ? 'The page has no stop for ' + names(out.cannot) + ': stop it at the radio.'
          : out.sent.join() === 'remote' ? 'Stop sent, waiting for the radio to stop transmitting.' : out.sent.length ? 'Stop sent to ' + names(out.sent) + ', waiting for the radio.'
            : out.stopped.length ? 'Stopped ' + names(out.stopped) + '.'
              : back.length ? 'Cancelled before it was sent: ' + back.map(askedName).join(', ') + '.' : out.any ? 'Stop sent to the radio.' : '';
      if (out.sent.length && this.timer) { const h = this.timer(() => this.expire(), CONFIRM_MS); if (h && h.unref) h.unref(); }
      this.fns.forEach(f => f(this));
      return out;
    }
    // an async stop has settled: false (or a rejection) is a failed stop; true with the source already ended confirms it
    settle(id, ok) {
      if (!this.asked.has(id)) return;
      if (ok && this.on.has(id)) return;   // sent: the source's own end confirms it
      this.asked.delete(id);
      this.said = ok ? 'Stopped ' + NAMES[id] + '.' : 'The stop of ' + NAMES[id] + ' failed: stop it at the radio.';
      this.fns.forEach(f => f(this));
    }
    // CONFIRM_MS after a stop: a source still on says its stop was sent but not confirmed, and the button stays red
    expire(now) {
      const t = now === undefined ? Date.now() : now, late = [];
      for (const [id, at] of [...this.asked]) {
        if (!this.on.has(id) && !this.early.has(id)) { this.asked.delete(id); continue; }
        if (t - at >= CONFIRM_MS) { this.asked.delete(id); if (!this.starts().some(x => x.id === id && x.stopped)) this.early.delete(id); late.push(id); }
      }
      if (!late.length) return late;
      this.said = late.includes('remote') ? 'Still keyed: stop it at the radio.' : 'Stop sent to ' + names(late) + ', not confirmed: check the radio.';
      this.fns.forEach(f => f(this));
      return late;
    }
    // the link closed: a stop sent and not yet confirmed never will be; the end the close brings is not a confirmation
    lost() {
      this.early.clear();
      if (!this.asked.size) return;
      const ids = [...this.asked.keys()];
      this.asked.clear();
      ids.forEach(id => this.dropped.add(id));
      this.said = 'The link closed before the radio confirmed the stop of ' + names(ids) + ': check the radio.';
      this.fns.forEach(f => f(this));
    }
    // the last end or stop, once: for the reason line beside the button
    take() { const s = this.said; this.said = ''; return s; }
  }

  // the page's keys for the one stop, ahead of every other key handler (capture phase): Esc stops from anywhere, a text
  // box included; Space or Enter on the transmit button, or on a PTT key added later (the front panel's), only ever stops
  // what sends, and never keys PTT.
  // act: { stop() the one stop, stopFirst() a stop if anything other than held PTT sends }; returns { add(key) }
  function keys(doc, button, act) {
    const buttons = new WeakSet([button]);   // a panel key redrawn away goes with its button
    doc.addEventListener('keydown', e => {
      // a held Enter, with Ctrl or without, presses a key, or sends a form's line, once: else JS8's CQ or a CW preset goes out again and again
      if (e.repeat && e.key === 'Enter' && e.target && (e.target.tagName === 'BUTTON' || e.target.tagName === 'INPUT')) { e.preventDefault(); e.stopPropagation(); return; }
      if (e.ctrlKey || e.metaKey || e.altKey) return;
      if (e.key === 'Escape') { act.stop(); return; }
      if (buttons.has(e.target) && (e.key === ' ' || e.key === 'Enter')) {
        e.preventDefault(); e.stopPropagation();
        if (!e.repeat) act.stopFirst();
      }
    }, true);
    return { add(key) { buttons.add(key); } };
  }

  // Space keys PTT only from the page itself: never while a button, a key (role or tabindex), a link or a form control
  // has focus, where Space is that control's own press (a panel key, the stop button)
  const CONTROL_TAGS = new Set(['BUTTON', 'INPUT', 'SELECT', 'TEXTAREA', 'A', 'SUMMARY', 'OPTION']);
  function spaceKeys(target) {
    if (!target || !target.tagName || target.tagName === 'BODY' || target.tagName === 'HTML') return true;
    if (CONTROL_TAGS.has(target.tagName) || target.isContentEditable) return false;
    const has = a => typeof target.hasAttribute === 'function' && target.hasAttribute(a);
    return !has('role') && !has('tabindex');
  }

  // A key that had the focus and went (its list drawn again, or the key switched off, even for a moment) drops the focus
  // on the page, where Space keys PTT: that press was meant for the key. One you left yourself is still there and on.
  // Asked at each Space on the page; true once for each key that went.
  function lostKey(doc) {
    let last = null, off = false;   // off: it was switched off when the focus left it
    doc.addEventListener('focusin', e => { last = e.target; off = false; }, true);
    doc.addEventListener('focusout', () => { off = !!last && !!last.disabled; }, true);
    doc.addEventListener('pointerdown', () => { last = null; }, true);
    return () => { const e = last; last = null; return !!e && (off || e.isConnected === false || !!e.disabled); };
  }

  const api = { Hub, NAMES, NO_STOP, QUIET_MS, CONFIRM_MS, keys, spaceKeys, lostKey, NO_SPACE: 'Space does not transmit inside Dashboard. Hold the key with a finger or the mouse.', LOST: 'The key you were on has gone, so Space did nothing. Press Space again to transmit.' };
  root.PmrTxStop = api;
  if (typeof window !== 'undefined' && !window.pmrTxStop) window.pmrTxStop = new Hub();
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
