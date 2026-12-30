/* The link to the radio: a session over any transport (Web Serial, the app's bridge, the demo radio in demo.js).
 * A transport has open(), write(bytes), close(), and calls onData(bytes) and onClose(why). */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const T = O.T;
  const clockNow = () => (typeof performance !== 'undefined' ? performance.now() : Date.now());

  class Emitter {
    constructor() { this.handlers = {}; }
    on(ev, fn) { (this.handlers[ev] = this.handlers[ev] || []).push(fn); return this; }
    off(ev, fn) { this.handlers[ev] = (this.handlers[ev] || []).filter(h => h !== fn); return this; }
    // A page's handler that throws is reported as 'fault' and the rest still run: a display bug must not
    // end the read loop, which would drop the link and leave the port open.
    emit(ev, arg) {
      for (const fn of this.handlers[ev] || []) {
        try { fn(arg); } catch (e) {
          if (typeof console !== 'undefined') console.error('OpenPMR: the ' + ev + ' handler failed', e);
          if (ev !== 'fault') this.emit('fault', { ev, error: e });
        }
      }
    }
  }

  // stop-takes-back: what a message starts, by the one stop's source names (txstop.js): { id, shown (it sends by itself,
  // so the transmit button shows it), apart (its source's own stop doesn't end it), off (the message that stops it),
  // target (text's) }, or null for anything else. opts.start names a start the message alone doesn't tell (settings.js, a
  // beacon switched on): brief, as nothing follows it but its answer.
  const TX_LOCK = 0x4000 + 169;   // the setting's row
  const NO_KEYS = 'The keyboard starts no sending inside Dashboard. Tap the key with a finger or the mouse.';
  const LOCKED = 'TX lock is on, so nothing is sent. Turn it off to transmit.';
  const TEXT_IDS = { 1: 'cw', 2: 'text', 3: 'text', 4: 'olivia', 5: 'hell' };
  function startOf(type, f) {
    if (type === T.FT8_SEND && f.action !== O.Ft8Send.STOP) return { id: 'ft8', shown: true, off: { action: 0, parity: f.parity, hz: f.hz, text: '' } };
    if (type === T.JS8_SEND && f.action === 4) return f.value ? { id: 'js8', shown: false, apart: true } : null;   // automatic replies
    if (type === T.JS8_SEND && f.action !== 0) return { id: 'js8', shown: true, off: { action: 0, value: 0, text: '' } };
    if (type === T.TEXT_SEND && (f.text || f.flags & O.TS.NOW)) return { id: TEXT_IDS[f.target], shown: !!(f.flags & O.TS.NOW), target: f.target, off: { target: f.target, flags: O.TS.CLEAR, text: '' } };
    if (isCallKey(type, f)) return { id: 'key', shown: false, apart: true };
    if (type === T.SSTV_SEND && f.action !== 0) return { id: 'sstv', shown: true, off: { action: 0, mode: 0 } };
    if (type === T.WSPR_CTL && f.action !== 0) return { id: 'wspr', shown: true, off: { action: 0, every: 0, hours: 0, dw: 0, tone: 0 } };
    return null;
  }
  // A press or hold of the front panel's 1 to 8 sends that slot on the radio's A-CALL screen. The page can't see which
  // screen is up, so one still waiting is taken back, and one on the wire is not counted: elsewhere it is a digit.
  const isCallKey = (type, f) => type === T.KEY && f.key >= 1 && f.key <= 8 && (f.action === O.KeyAction.PRESS || f.action === O.KeyAction.HOLD);
  // whether a frame says the radio sends nothing of this start's kind
  function idleOf(x, type, f) {
    if (!x.replies.includes(type)) return false;
    return type === T.TEXT_STATE ? f.target === x.target && !f.queued : type === T.SSTV_TX ? f.state !== 1 && f.state !== 2 : !f.run;
  }
  // the source a message stops, 'all' for control given back, or null
  function stopOf(type, f) {
    if (type === T.CONTROL) return f.want ? null : 'all';
    if (type === T.FT8_SEND || type === T.SSTV_SEND || type === T.JS8_SEND) {
      return f.action !== 0 ? null : type === T.FT8_SEND ? 'ft8' : type === T.JS8_SEND ? 'js8' : 'sstv';
    }
    if (type === T.WSPR_CTL) return f.action === 0 ? 'wspr' : null;
    return type === T.TEXT_SEND && f.flags === O.TS.CLEAR && !f.text ? TEXT_IDS[f.target] : null;
  }

  // Why the app at home changes nothing for a paired device now: ERROR 7's detail (app/link/src/hub.rs why), 0xE8 to 0xEC the rows
  // of STARTS_TX in their order. app/connector/src/main.rs says the same.
  const row = name => name + ' is on at home. Turn it off there to tune from here.';
  const AT_HOME = {
    0xE4: "The computer at home doesn't know yet whether the radio is set to send by itself. Try again in a few seconds.",
    0xE5: 'The radio at home is sending, or a schedule or automatic replies run there. Stop it from here, or wait until it is done.',
    0xE6: "The computer at home is updating the radio's firmware. Wait until it is done.",
    0xE8: row('The CW beacon'), 0xE9: row('The APRS beacon'), 0xEA: row('The KISS TNC'), 0xEB: row('VOX'), 0xEC: row('PTT by USB RTS') };

  class Session extends Emitter {
    constructor(transport, opts) {
      super();
      opts = opts || {};
      this.t = transport;
      this.name = opts.name || 'OpenPMR';
      this.now = opts.now || clockNow;
      this.utc = opts.utc || Date.now; // the wall clock TIME_SET sends
      this.rtt = 0; // the last PING to PONG round trip, ms (HELLO's until the first PONG)
      this.timeAt = null; // when TIME_SET last went
      this.crypt = null; this.hop = null; this.noise = null; this.sat = null; this.tuner = null; this.scan = null; // the latest CRYPT_STATE and HOP_STATE
      this.replyMs = opts.replyMs || 1000;
      this.dec = new O.Decoder();
      this.seq = 0;
      this.pending = null;
      this.queue = Promise.resolve();
      this.aside = new Map();   // requestNow's, by sequence number
      this.waits = new Set();   // the requests of a group (opts.group) not sent yet, each { group, tag }
      // stop-takes-back: the starts asked for and not known to have ended: waiting (not sent), on the wire, not answered in
      // time (late: a radio that was only slow does it yet), or stopped and not idle yet
      this.starts = [];
      this.stops = 0; // how often everything was taken back: a page that reads before it starts compares it
      this.connected = false;
      this.radio = null;
      this.access = O.Access.LISTEN;
      this.state = null;
      this.ptt = { on: 0, reason: 0, txcheck: 0 };
      this.meters = null; this.metersAt = 0; // the latest METERS and when (rigctl.js)
      this.lastFrame = null;
      this.gaps = 0;
      this.drops = null; // the link's drop counts from the latest 1.2 PONG; null from a 1.1 radio or before the first
      this.dropsGrew = null; // how much each grew since the PONG before (the first PONG counts from 0)
      this.keep = new O.PttKeepAlive(on => this.send(T.PTT, { on }));
    }

    // The first HELLO. While a CAT program transmits over the same port the radio refuses it (cat-unkey-3): with
    // opts.wait the page keeps the port open and asks again every 2 s until that over ends ('held' says so once) or the
    // session is closed (the error has closed: true). The port stays open meanwhile, as opening and closing it moves its
    // lines, which can end the other program's over. Without, it throws, and its close leaves the lines alone: nobody
    // asked for that try to end.
    async open(opts) {
      this.t.onData = b => this.feed(b);
      this.t.onClose = why => this.lost(why);
      await this.t.open();
      this.connected = true;
      let ack = null, helloAt = 0;
      for (let told = false; !ack;) {
        helloAt = this.now();
        try {
          ack = await this.request(T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor,
            max_payload: O.PAYLOAD_MAX, name: this.name }, [T.HELLO_ACK]);
        } catch (e) {
          if (told && !this.connected) throw Object.assign(e, { closed: true });
          if (e.code !== O.Err.BUSY || e.detail !== O.WHY_CAT_KEYED) throw e;
          if (!opts || !opts.wait) {
            this.t.shared = true;
            throw Object.assign(new Error(O.CAT_KEYED_TEXT + '.'), { code: e.code, detail: e.detail });
          }
          if (!told) { told = true; this.emit('held', { text: O.CAT_KEYED_TEXT }); }
          this.waiting = true;
          await new Promise(r => {
            const timer = setTimeout(r, opts.stepMs || 2000);
            this.askAgain = () => { clearTimeout(timer); r(); };
          });
          this.waiting = false;
          if (!this.connected) throw Object.assign(new Error('Closed while it waited.'), { closed: true });
        }
      }
      if (ack.major !== O.VERSION.major) {
        const which = ack.major > O.VERSION.major ? 'this page' : "the radio's firmware";
        await this.close();
        throw new Error('The radio speaks protocol ' + ack.major + '.' + ack.minor + ' and this page speaks '
          + O.VERSION.major + '.' + O.VERSION.minor + '. Update ' + which + '.');
      }
      this.radio = ack;
      this.access = ack.access;
      this.rtt = Math.round(this.now() - helloAt);
      this.emit('access', { access: ack.access, reason: 0 });
      this.timeTick(true);
      return ack;
    }

    // HELLO again on a link that stayed up while the radio changed program (Bluetooth: the update's writer, then the
    // new firmware after its restart): the new HELLO_ACK replaces the old one.
    async rehello() {
      const ack = await this.request(T.HELLO, { major: O.VERSION.major, minor: O.VERSION.minor,
        max_payload: O.PAYLOAD_MAX, name: this.name }, [T.HELLO_ACK]);
      this.radio = ack;
      this.access = ack.access;
      this.emit('access', { access: ack.access, reason: 0 });
      return ack;
    }

    has(cap) { return !!(this.radio && (this.radio.caps & cap)); }
    has2(cap) { return !!(this.radio && (this.radio.caps2 & cap)); }   // HELLO_ACK's second word: 0 from an older radio
    nextSeq() { this.seq = (this.seq + 1) & 0xFF; return this.seq; }
    // Why this page starts no sending now, in words, or '': TX lock is on, as far as the radio has said. The radio has the last
    // word: a start that isn't known here goes to it, and it refuses. JS8's automatic replies and a beacon's row are settings.
    // Inside Dashboard nothing that a key of the keyboard did last starts a sending, a press of the front panel's keys included
    // (byKeys: app.js); the later pieces of a text already begun (o.more) go on.
    barred(type, f, o) {
      if (this.t && this.t.whole && this.byKeys && this.byKeys(type) && !(o && o.more)
        && ((o && o.start) || startOf(type, f) || type === T.KEY || (type === T.TUNER_CTL && f.action) || (type === T.SWEEP && f.op === O.SweepOp.START) || (type === T.PTT && f.on))) return NO_KEYS;
      if (o && o.start) return '';
      const s = startOf(type, f), starts = s ? !s.apart : (type === T.TUNER_CTL && !!f.action) || (type === T.SWEEP && f.op === O.SweepOp.START) || (type === T.PTT && !!f.on);
      return starts && this.locked ? LOCKED : '';
    }
    bars(type, f, o) { const no = this.barredBy = this.barred(type, f, o); if (no) this.emit('barred', no); return no; }
    send(type, fields, o) {
      if (!this.connected || this.bars(type, fields, o)) return -1;
      const id = stopOf(type, fields);   // a stop goes ahead of the queue, so what it stops must not follow it
      if (id) this.takeBack(id === 'all' ? undefined : id);
      const seq = this.nextSeq();
      this.t.write(O.encode(type, seq, fields));
      if (id) for (const x of this.starts) if (id === 'all' || (x.id === id && (!x.target || x.target === fields.target))) { x.stopped = true; x.offs.push(seq); }
      return seq;
    }
    // the stop of one start, by its own message (its page's stop may go by the mode the radio is in now)
    stopStart(x) { return !!x.off && this.send(x.type, x.off) >= 0; }
    // A frame against the starts on the wire. One not answered in time, or stopped, ends with the radio's own word: its
    // refusal, or idle in its answer, its stop's, or a report after the radio is known to have read past it (past).
    follow(fr, f) {
      const err = fr.type === T.ERROR, seq = err ? f.about_seq : fr.seq, gone = fr.type === T.ACCESS && f.access !== O.Access.CONTROL, over = [];
      for (const x of this.starts) {
        if (!x.sent) continue;
        const its = err ? f.about_type === x.type : x.replies.includes(fr.type) || fr.type === T.ACCESS;
        if (its && err && x.late && seq === x.seq) { x.refused = true; over.push(x); continue; }
        if (its && ((seq === x.seq && x.late && fr.type !== T.ACCESS) || x.offs.includes(seq))) x.answered = true;
        if (gone || (fr.type === T.PONG && x.at < this.pingAt && f.token === (this.pingAt >>> 0))) x.past = true;
        if ((x.answered || (x.late && x.past)) && (x.brief || idleOf(x, fr.type, f))) over.push(x);
      }
      if (!over.length) return;
      this.starts = this.starts.filter(x => !over.includes(x));
      for (const x of over) this.emit('starts', { id: x.id, refused: !!x.refused, ended: !x.brief, stopped: x.stopped });
    }

    // stop-takes-back: every start still waiting in the queue, of one source or of all, is never sent: its promise ends
    // now with "Cancelled before it was sent." and e.takenBack. One already on the wire stays (its stop follows it).
    // Settings, the frequency and stops keep their turn. Returns the sources taken back.
    takeBack(id) {
      if (!id) this.stops++;
      const back = this.starts.filter(x => !x.sent && (!id || x.id === id));
      if (!back.length) return [];
      this.starts = this.starts.filter(x => !back.includes(x));
      for (const x of back) { x.back = true; x.reject(Object.assign(new Error('Cancelled before it was sent.'), { takenBack: true })); }
      this.emit('starts', {});
      return [...new Set(back.map(x => x.id))];
    }

    // The sending was ended, and not by this page's own stop: what waits here isn't sent, a start on the wire is stopped
    // behind it, and each sender that hands the radio its text in pieces drops the rest ('halt').
    halt() {
      this.takeBack();
      for (const x of this.starts) if (x.sent && !x.answered && !x.apart) this.stopStart(x);
      this.emit('halt', {});
    }

    // One request at a time; its reply (same sequence) or its ERROR settles it, else 1 s passes.
    // item: a type answered many times before the reply (CHAN before CHAN_END); then it settles { items, end }.
    // opts.ms: this request's reply time instead of the 1 s. opts.tag: an object of the caller's; its request goes
    // out only while tag.cancelled is unset, sets tag.sent when it goes, and is this.pending.tag while unanswered.
    // opts.group: a name for the starts one stop takes back while they wait (requestNow's group).
    // opts.start: the source it starts, when the message alone doesn't tell; every start is kept in this.starts until it
    // is answered, and one not answered in time or stopped until the radio says it is over (follow).
    request(type, fields, replies, item, opts) {
      const no = this.connected && this.bars(type, fields, opts);
      if (no) return Promise.reject(new Error(no));
      const ms = (opts && opts.ms) || this.replyMs, group = opts && opts.group, tag = (opts && opts.tag) || (group ? {} : undefined);
      const wait = group ? { group, tag } : null;
      if (wait) this.waits.add(wait);
      const start = opts && opts.start ? { id: opts.start, shown: false, brief: true } : startOf(type, fields);
      if (start) Object.assign(start, { type, replies, offs: [] });
      const run = () => new Promise((resolve, reject) => {
        this.waits.delete(wait);
        if (start && start.back) { resolve(null); return; }   // its own promise has ended already
        if (tag && tag.cancelled) { reject(new Error('Cancelled before it was sent.')); return; }
        if (!this.connected) { reject(new Error('Not connected.')); return; }
        const seq = this.nextSeq();
        const late = () => {
          this.pending = null;
          if (start) start.late = true;
          reject(new Error('The radio did not answer ' + O.NAMES[type] + ' within ' + ms + ' ms.'));
        };
        const timer = setTimeout(late, ms);
        this.pending = { seq, type, replies, resolve, reject, timer, late, item, items: [], ms, tag, start };
        if (tag) tag.sent = true;
        if (start) Object.assign(start, { sent: true, seq, at: this.now() });
        if (start && start.id === 'key') this.keyAt = Infinity;   // until its answer, or none in time
        this.t.write(O.encode(type, seq, fields));
      });
      const p = this.queue.then(run, run);
      this.queue = p.catch(() => {});
      if (!start) return p;
      return new Promise((resolve, reject) => {
        start.reject = reject;
        this.starts.push(start);
        const end = e => {
          if (start.id === 'key' && start.sent) this.keyAt = this.now();
          if (start.back || !this.starts.includes(start)) return;
          const refused = !!(e && e.code !== undefined);
          if (!refused && this.connected && !start.apart && (start.late || (start.answered && start.stopped && !start.brief))) { this.emit('starts', {}); return; }
          this.starts = this.starts.filter(x => x !== start);
          this.emit('starts', { id: start.id, refused });
        };
        p.then(v => { end(); resolve(v); }, e => { end(e); reject(e); });
        this.emit('starts', {});
      });
    }
    // A stop: sent at once, ahead of every request that waits, and settled as a request is, by its own number. Every
    // start of its group still waiting is cancelled, as it would go out after it.
    requestNow(type, fields, replies, group) {
      for (const w of this.waits) if (group && w.group === group) w.tag.cancelled = true;
      if (!this.connected) return Promise.reject(new Error('Not connected.'));
      return new Promise((resolve, reject) => {
        const seq = this.nextSeq();
        const end = (fn, v) => { clearTimeout(timer); this.aside.delete(seq); fn(v); };
        const timer = setTimeout(() => end(reject, new Error('The radio did not answer ' + O.NAMES[type] + ' within ' + this.replyMs + ' ms.')), this.replyMs);
        this.aside.set(seq, { type, replies, resolve: v => end(resolve, v), reject: e => end(reject, e) });
        this.t.write(O.encode(type, seq, fields));
      });
    }
    refusal(type, f) {
      const near = this.t.near;   // inside Dashboard, with the radio on this computer's cable
      if (this.t.whole && f.code === O.Err.NOT_ON_LINK) return Object.assign(new O.OprotoError(f.code, NOT_HERE), { detail: f.detail, why: NOT_HERE });
      if (near && f.code === O.Err.NOT_ON_LINK) return Object.assign(new O.OprotoError(f.code, HERE), { detail: f.detail });
      if (near && f.code === O.Err.BUSY && AT_HOME[f.detail]) return Object.assign(new O.OprotoError(f.code, AT_HOME[f.detail].replace(/ at home/g, '')), { detail: f.detail });
      if (this.t.far && f.code === O.Err.NOT_ON_LINK) {   // the app at home said it, not the radio
        return Object.assign(new O.OprotoError(f.code, 'Not available from here: ' + (f.detail === 3
          ? 'this device may only listen. Someone at home can tick "May tune" for it in the app.'
          : 'over this line the radio can be listened to and tuned.')), { detail: f.detail });
      }
      if (this.t.far && f.code === O.Err.BUSY && AT_HOME[f.detail]) return Object.assign(new O.OprotoError(f.code, AT_HOME[f.detail]), { detail: f.detail });
      const e = new O.OprotoError(f.code, 'The radio refused ' + O.NAMES[type] + ': ' + (O.ERRORS[f.code] || 'code ' + f.code) + '.');
      e.detail = f.detail;
      return e;
    }
    dropAside(why) { for (const a of [...this.aside.values()]) a.reject(new Error(why)); }
    settle(ok, value) {
      const p = this.pending;
      this.pending = null;
      clearTimeout(p.timer);
      if (p.start) p.start.answered = true;
      for (const x of this.starts) if (x.late) x.past = true;   // asked after them, and the radio reads in order
      if (ok) p.resolve(p.item ? { items: p.items, end: value } : value); else p.reject(value);
    }

    feed(bytes) {
      for (const fr of this.dec.feed(bytes, this.now())) {
        let f;
        try { f = O.decodePayload(fr.type, fr.payload); } catch (e) { continue; } // unknown or unreadable: ignored (§7)
        if (fr.type === T.SETTING && f.item === TX_LOCK) this.locked = !!f.value;
        const a = this.aside.get(fr.seq);
        if (a && a.replies.includes(fr.type)) { a.resolve(f); if (fr.type === T.SETTING) this.emit('setting', f); }   // as a request's below
        else if (a && fr.type === T.ERROR && f.about_seq === fr.seq && f.about_type === a.type) { a.reject(this.refusal(a.type, f)); continue; }
        const p = this.pending;
        if (p && p.item === fr.type && fr.seq === p.seq) {
          p.items.push(f); clearTimeout(p.timer); p.timer = setTimeout(p.late, p.ms); continue;
        }
        if (p && fr.seq === p.seq && p.replies.includes(fr.type)) {
          this.settle(true, f);
          // a SETTING answering this client's own request goes out too (without the pushed flag), so every view
          // that shows the item follows a change made in another
          if (fr.type === T.SETTING) this.emit('setting', f);
        }
        else if (p && fr.type === T.ERROR && f.about_seq === p.seq && f.about_type === p.type) {
          this.settle(false, this.refusal(p.type, f));
          continue;
        }
        this.follow(fr, f);
        this.dispatch(fr, f);
      }
    }

    dispatch(fr, f) {
      switch (fr.type) {
        case T.STATE: this.state = f; this.emit('state', f); break;
        case T.METERS: this.meters = f; this.metersAt = this.now(); this.emit('meters', f); break;
        case T.TX_STATE: this.emit('txstate', f); break;   // power-limit
        case T.SPECTRUM:
          if (this.lastFrame !== null && ((this.lastFrame + 1) & 0xFFFF) !== f.frame) this.gaps++;
          this.lastFrame = f.frame;
          this.emit('spectrum', f);
          break;
        case T.ACCESS:
          this.access = f.access;
          if (f.access !== O.Access.CONTROL) { this.keep.drop(); this.takeBack(); }
          this.emit('access', f);
          this.timeTick(true);
          break;
        case T.PTT_STATE:
          this.ptt = f;
          if (!f.on) this.keep.drop();
          this.emit('ptt', f);
          // a protection, the TX timer, TX lock, the operator: not another's key-up (4) or no control (2), nor a message
          // cut on its way (busy, 51), which end nothing that runs
          if (!f.on && f.reason && f.reason !== 2 && f.reason !== 4 && f.txcheck !== 51) this.halt();
          break;
        // stop-empties: another program's stop, or the app's own, as the hub hands it on (app/link/src/hub.rs, tell_stop)
        case T.TEXT_SEND: case T.FT8_SEND: case T.JS8_SEND: case T.SSTV_SEND: case T.WSPR_CTL: if (stopOf(fr.type, f)) this.halt(); break;
        case T.PING: if (this.connected) this.t.write(O.encode(T.PONG, fr.seq, { token: f.token })); break;
        case T.PONG:
          if (this.pingAt !== undefined && f.token === (this.pingAt >>> 0)) this.rtt = Math.round(this.now() - this.pingAt);
          this.noteDrops(f);
          break;
        case T.CRYPT_STATE: this.crypt = f; this.emit('crypt', f); break;
        case T.HOP_STATE: this.hop = f; this.emit('hop', f); break;
        case T.NOISE_STATE: this.noise = f; this.emit('noise', f); break;
        case T.SCAN_STATE: this.scan = f; this.emit('scan', f); break;   // ctl-scan
        case T.WSPR_STATE: this.wspr = f; this.emit('wspr', f); break;   // wspr-send-3
        case T.SWEEP: if (f.op === O.SweepOp.STATE) this.sweep = f; this.sweepSeq = fr.seq; this.emit('sweep', f); break;   // sweep-app
        case T.SAT_STATE: this.sat = f; this.emit('sat', f); break;
        case T.TEXT: this.emit('text', f); break;
        case T.AUDIO: this.emit('audio', f); break;
        case T.IQ: this.emit('iq', f); break;
        case T.SUBSCRIBED: this.emit('subscribed', f); break;   // the radio pauses the audio by a push of its own
        case T.TEXT_STATE: f.seq = fr.seq; this.emit('textstate', f); break;
        case T.TUNER_STATE: this.tuner = f; this.tunerSeq = fr.seq; this.emit('tuner', f); break;   // nav-stop: a tune shows in the one stop
        case T.GPS: this.emit('gps', f); break;
        case T.FT8_LIST: this.emit('ft8list', f); break;
        case T.FT8_STATE: this.emit('ft8state', f); break;
        case T.FT8_TX: this.emit('ft8tx', f); break;
        case T.JS8_TX: this.js8tx = f; this.emit('js8tx', f); break;   // kept: a page opened later reads its AUTO
        case T.SSTV_ROW: this.emit('sstvrow', f); break;
        case T.SSTV_TX: this.emit('sstvtx', f); break;
        case T.WEFAX_LINE: this.emit('wefaxline', f); break;
        case T.WEFAX_STATE: this.emit('wefaxstate', f); break;
        case T.FT8_STATION: this.emit('ft8station', f); break;
        case T.JS8_LIST: this.emit('js8list', f); break;
        case T.JS8_MSG: this.emit('js8msg', f); break;
        case T.JS8_TABLE: this.emit('js8table', f); break;
        case T.JS8_CTL: this.emit('js8ctl', f); break;
        case T.DECODE: this.emit('decode', f); break;
        case T.PACKET: this.emit('packet', f); break;
        case T.SETTING:
          if (f.flags & O.SF.PUSHED) this.emit('setting', f);
          if (f.flags & O.SF.PUSHED && f.item === TX_LOCK && f.value) this.halt();   // turned on at the radio
          break;
        case T.ERROR: this.emit('error', f); break;
        case T.UPDATE_STATE: this.emit('updstate', f); break;   // the serial update (serial-update.js)
        case T.UPDATE_ACK: this.emit('updack', f); break;
        default: break;
      }
    }

    // Keeps a 1.2 PONG's drop counts and their growth, and tells the page when any grew. A 1.1 PONG has none.
    noteDrops(f) {
      if (f.too_big === undefined) return null;
      const counts = {}, grew = {};
      let any = false;
      for (const k of O.PONG_COUNTS) {
        counts[k] = f[k];
        grew[k] = this.drops ? (f[k] - this.drops[k]) >>> 0 : f[k]; // u32 counters: a wrap still gives the growth
        if (grew[k]) any = true;
      }
      this.drops = counts; this.dropsGrew = grew;
      if (any) this.emit('drops', { counts, grew });
      return grew;
    }

    getState() { return this.request(T.STATE_GET, {}, [T.STATE]); }
    // ctl-scan: action 0 stop, 1 start, 2 skip; kind 0 as the radio's keys, 1 band, 2 channels; down for down. A stop goes
    // at once, and takes back every start and skip still waiting.
    scanCtl(action, kind = 0, down = false) {
      const f = { action, kind, dir: down ? 1 : 0 };
      if (action === 0) return this.requestNow(T.SCAN_CTL, f, [T.SCAN_STATE], 'scan');
      return this.request(T.SCAN_CTL, f, [T.SCAN_STATE], null, { group: 'scan' });
    }
    setState(fields) {   // app-hand: by (O.By) says a person did it; a radio without the capability would refuse the field
      const f = Object.assign({}, fields);
      if (!this.has2(O.Cap2.HAND)) delete f.by;
      return this.request(T.STATE_SET, f, [T.STATE]);
    }
    vfo(fields) { return this.request(T.VFO_CTL, fields, [T.STATE]); }   // ctl-vfo: A/B, A=B, split, RIT, XIT
    subscribe(stream, rate, points, now) {   // now: a stop, ahead of what waits
      if (stream === O.Stream.SPECTRUM) this.lastFrame = null;
      return this[now ? 'requestNow' : 'request'](T.SUBSCRIBE, { stream, rate, points: points || 0 }, [T.SUBSCRIBED]);
    }
    askControl() { return this.send(T.CONTROL, { want: 1 }); }
    giveControl() { this.keep.release(); return this.send(T.CONTROL, { want: 0 }); }
    pttOn() {
      if (!this.connected || !this.has(O.Cap.PTT) || this.keep.held || this.bars(T.PTT, { on: 1 })) return false;
      return this.keep.press(this.now());
    }
    pttOff() { return this.keep.release(); }
    // Another program's stop: PTT off goes out even with no key-up held here, as VOX may be what it means to stop.
    // Over the line to a radio at home a stop is the one thing about sending that goes through (app/link/src/hub.rs remote_rule).
    pttStop() { return this.pttOff() || (this.connected && (this.has(O.Cap.PTT) || !!this.t.far || !!this.t.held) && this.send(T.PTT, { on: 0 }) >= 0); }
    // The stops any link may send for what this page didn't start: PTT off ends an APRS frame, VOX's TX and a tune; the
    // text clears end any link's text, the CW beacon and A-CALL's run (3 is RTTY too). Never a key-up. True when one went.
    stopAny() {
      let sent = !!this.pttStop();
      if (this.connected && this.t && this.t.whole) {   // HELLO_ACK names no sending there, but every stop goes through
        for (const [type, f] of [[T.FT8_SEND, { action: 0, parity: 0, hz: 0, text: '' }], [T.JS8_SEND, { action: 0, value: 0, text: '' }], [T.SSTV_SEND, { action: 0, mode: 0 }],
          [T.WSPR_CTL, { action: 0, every: 0, hours: 0, dw: 0, tone: 0 }], ...[1, 2, 3, 4, 5].map(target => [T.TEXT_SEND, { target, flags: O.TS.CLEAR, text: '' }])]) sent = this.send(type, f) >= 0 || sent;
        return sent;
      }
      if (this.connected && this.has(O.Cap.TEXT_SEND)) for (const target of this.has2(O.Cap2.HELL) ? [1, 3, 4, 5] : [1, 3, 4]) sent = this.send(T.TEXT_SEND, { target, flags: O.TS.CLEAR, text: '' }) >= 0 || sent;
      return sent;
    }
    // A key 1 to 8 went to the radio and may have started an A-CALL slot no TX_STATE shows yet: until 1 s after its answer
    keyJustSent() { return this.keyAt !== undefined && this.now() - this.keyAt < 1000; }
    // Also the keep-alive: the radio closes a session with no frame for 5 s, so an idle page pings every 2 s.
    pttTick() {
      const now = this.now();
      if (this.connected && this.radio && !this.t.hubPings && now - (this.pingAt || 0) >= 2000) { // the app's hub pings itself
        this.pingAt = now;
        this.send(T.PING, { token: now >>> 0 });
      }
      this.timeTick(false);
      return this.keep.tick(now);
    }
    // The app's clock for hopping's time base (TIME_SET, hop cap bit 20, needs control): after HELLO, on taking
    // control and every 30 s. It carries the last PING round trip; the radio adds half of it to the time.
    timeTick(now) {
      if (!this.connected || !this.has(O.Cap.HOP) || this.access !== O.Access.CONTROL) { this.timeAt = null; return false; }
      const t = this.now();
      if (!now && this.timeAt !== null && t - this.timeAt < 30000) return false;
      if (now && this.timeAt !== null && t - this.timeAt < 1000) return false; // a second ACCESS right after HELLO
      this.timeAt = t;
      this.send(T.TIME_SET, { utc_ms: Math.floor(this.utc()), rtt_ms: Math.max(0, Math.min(0xFFFF, this.rtt)) });
      return true;
    }
    // Text for the radio's CW keyer (target 1), RTTY (2) or PSK (3). Needs control, as PTT does.
    textSend(text, target) {
      if (!this.connected || !this.has(O.Cap.TEXT_SEND) || this.access !== O.Access.CONTROL) return false;
      this.textSeq = this.send(T.TEXT_SEND, { target: target || 1, flags: 1, text }, { more: true });   // its refusal comes as an 'error'
      return this.textSeq < 0 ? false : this.textSeq;
    }

    // o.bye false: no BYE (the radio may run the stock firmware now, and the frame would reach its CAT parser)
    async close(o) {
      if (!this.connected) return;
      this.keep.release();
      this.takeBack();
      if (!(o && o.bye === false)) this.send(T.BYE, {});
      this.connected = false;
      this.starts = [];
      if (this.pending) this.settle(false, new Error('Closed.'));
      this.dropAside('Closed.');
      try { await this.t.close(); } finally { this.emit('close', { why: 'closed' }); }
    }
    // cat-unkey-3: while open() waits for another program's over: the PTT off of both kinds of CAT program, for one that
    // is gone and left the radio keyed. Each in a packet of its own, as the radio tells the two kinds apart by a packet's
    // first bytes. Then it asks again at once. False: nothing to stop, as the wait is over.
    async stopOther(gapMs) {
      for (const off of O.CAT_PTT_OFFS) {
        if (!this.connected || this.radio) return false;
        await this.t.write(Uint8Array.from(off));
        await new Promise(r => setTimeout(r, gapMs === undefined ? 50 : gapMs));
      }
      if (this.askAgain) this.askAgain();
      return true;
    }

    lost(why) {
      if (!this.connected) return;
      this.connected = false;
      this.keep.drop();
      this.takeBack();
      this.starts = [];
      if (this.pending) this.settle(false, new Error('The link dropped.'));
      this.dropAside('The link dropped.');
      this.emit('close', { why: why || 'lost' });
    }
  }

  // Web Serial: USB (CDC-ACM) or Bluetooth SPP. Line signals per the RTS rule (docs/protocol.md §6.5):
  // opening raises DTR and RTS, so RTS goes low at once and stays low; frames key, RTS never does. The call is made
  // twice: on Windows (Chrome 159, a stock V3.7.2 radio watched over SWD, #161) one call left RTS high until the port
  // closed, with no error, and the same call twice brought it low. Harmless on OpenPMR (§6.5), but a stock radio with
  // PTT by RTS on would key.
  class SerialTransport {
    static supported() { return typeof navigator !== 'undefined' && 'serial' in navigator; }
    static async pick() { return new SerialTransport(await navigator.serial.requestPort()); }
    constructor(port, baudRate) { this.port = port; this.baudRate = baudRate || 115200; this.label = 'USB or Bluetooth serial'; }
    async open() {
      await this.port.open({ baudRate: this.baudRate });
      await this.port.setSignals({ dataTerminalReady: true, requestToSend: false });
      await this.port.setSignals({ dataTerminalReady: true, requestToSend: false });
      this.closing = false;
      this.writer = this.port.writable.getWriter();
      this.reading = this.readLoop();
    }
    async readLoop() {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          const { value, done } = await this.reader.read();
          if (done) break;
          if (value && this.onData) this.onData(value);
        }
      } catch (e) { /* unplugged or out of range */ }
      try { this.reader.releaseLock(); } catch (e) { /* already released */ }
      if (!this.closing && this.onClose) this.onClose('lost');
      if (!this.closing) this.close().catch(() => {}); // frees the port, so Connect works again without a reload
    }
    write(bytes) { return this.writer.write(bytes).catch(() => { if (!this.closing && this.onClose) this.onClose('lost'); }); }
    async close() {
      this.closing = true;
      try { await this.writer.ready; this.writer.releaseLock(); } catch (e) { /* port gone */ }
      try { await this.reader.cancel(); } catch (e) { /* port gone */ }
      await this.reading;
      // shared: another program transmits over this port and a try nobody waited on ends: DTR falling would end that over
      if (!this.shared) try { await this.port.setSignals({ dataTerminalReady: false, requestToSend: false }); } catch (e) { /* port gone */ }
      try { await this.port.close(); } catch (e) { /* port gone */ }
    }
  }

  // The OpenPMR app's own serial bridge (app/link/src/serial.rs), used in place of Web Serial when the page runs in the app.
  // The bridge finds the radio by its USB ids (no chooser unless there are two) and opens the port with DTR on and RTS
  // off before it answers, so before the first write. `bridge` is Tauri's core (invoke, Channel), or a fake in tests.
  const radioError = msg => Object.assign(new Error(msg), { name: 'NotFoundError' });
  class NativeTransport {
    static bridge() { return root.__TAURI__ && root.__TAURI__.core ? root.__TAURI__.core : null; }
    static supported() { return !!NativeTransport.bridge(); }
    static find(bridge) { return (bridge || NativeTransport.bridge()).invoke('serial_find'); }
    // choose(ports) picks one of two or more, or returns nothing to cancel.
    // homes: the names of the radios at home this device is paired with (home-ui.js).
    static async pick(choose, bridge, homes) {
      const b = bridge || NativeTransport.bridge();
      const ports = (await b.invoke('serial_find')).concat((homes || []).map(n => ({ home: n, vid: 'home', pid: n })));
      if (!ports.length) throw radioError('No radio found on USB');
      const port = ports.length === 1 ? ports[0] : await choose(ports);
      if (!port) throw radioError('No radio picked');
      return new NativeTransport(port, 115200, b);
    }
    constructor(port, baudRate, bridge) {
      this.port = port; this.baudRate = baudRate || 115200; this.bridge = bridge || NativeTransport.bridge();
      this.info = { usbVendorId: port.vid, usbProductId: port.pid };
      this.far = !!port.home;   // over the line to the app at home (app/link/src/road.rs), which decides what may be done from here
      this.label = this.far ? 'radio at home (' + port.home + ')' : 'USB serial, ' + port.path;
      this.hubPings = true; // the app's hub (app/link/src/hub.rs) owns the port and keeps the session open
    }
    async open() {
      const b = this.bridge, data = new b.Channel(), events = new b.Channel();
      data.onmessage = m => { if (!this.closing && this.onData) this.onData(m instanceof ArrayBuffer ? new Uint8Array(m) : Uint8Array.from(m)); };
      events.onmessage = e => { if (e && e.kind === 'looks' && !this.closing) { if (this.onLooks) this.onLooks(e.why); }
        if (e && e.kind === 'lost') { this.why = e.why; this.lost(e.again === false ? 'home: ' + e.why : 'lost'); } };
      this.closing = this.gone = false; this.sent = Promise.resolve();
      // The app says why a line can't be opened and whether trying again makes sense: over, for the page's own tries
      const no = e => { throw Object.assign(new Error((e && (e.why || e.message)) || String(e)), { over: !!e && e.again === false, closed: this.closing }); };
      this.id = this.far ? await b.invoke('home_open', { name: this.port.home, byHand: !this.quiet, data, events }).catch(no) : await b.invoke('hub_open', { path: this.port.path, baud: this.baudRate, dtr: true, rts: false, data, events });
    }
    lost(why) {
      if (this.closing) return;
      if (this.onClose) this.onClose(why || 'lost');
      this.close().catch(() => {}); // frees the port, so Connect works again
    }
    write(bytes) {
      if (this.id === undefined || this.closing) return Promise.resolve();
      // One call at a time: the app may handle two that overlap in either order, and frames must reach the radio as sent
      const data = Array.from(bytes);
      this.sent = this.sent.then(() => this.gone ? null : this.bridge.invoke('hub_write', { port: this.id, data }))
        .catch(() => { this.gone = true; this.lost(); });
      return this.sent;
    }
    // A radio at home that is still being looked for: no more of that.
    halt() { if (this.far && this.id === undefined) this.bridge.invoke('home_stop', {}).catch(() => {}); }
    async close() {
      const first = !this.closing;
      this.closing = true;
      if (first) this.halt();
      if (first && this.id !== undefined && !this.gone) { // what was written before the close goes first; a stuck call holds it up 500 ms at most
        let cap; await Promise.race([this.sent, new Promise(r => { cap = setTimeout(r, 500); })]); clearTimeout(cap); this.gone = true;
      }
      if (first && this.id !== undefined) { try { await this.bridge.invoke('hub_close', { id: this.id }); } catch (e) { /* port gone */ } }
    }
  }

  // Inside Dashboard ("Pages of your own", tools/radio-connector/design.md) the connector has the radio, on this computer's
  // cable or at home, and this page speaks to it through window.radioPage (app/connector/src/page.rs is the other end): a
  // text is base64 of whole frames, an object is a word. open() waits for as long as it takes until the connector says that
  // there is a radio; onWait gets the reason meanwhile, onSay what the connector has to say. PING every 2 s (pttTick) is
  // answered by the connector, so silence means that it is gone, and a new one says at the next PING that it is new.
  const HERE = 'Not available inside Dashboard: here the radio can be listened to and tuned.';
  const NOT_HERE = 'Not available inside Dashboard: the encryption keys and the firmware are changed in the OpenPMR app.';
  const QUIET = 7000;
  // whole: on this computer's cable, with a connector that lets the page change all that doesn't send ({"up"}'s "whole").
  // Then it is no far end (far false); onWhole says it before the session opens.
  class PageTransport {
    static door() { return root.radioPage && typeof root.radioPage.send === 'function' ? root.radioPage : null; }
    static supported() { return !!PageTransport.door(); }
    // The radio's firmware, which the connector writes ({"up"}'s "writes"; app/connector/src/firmware.rs): its words go to
    // whoever listens, or to `stray`, whatever became of this page's session, for the radio restarts twice meanwhile.
    // waits: the radio's own writer is there and no firmware, so there is no session; model: that radio's.
    static firmware() {
      const door = PageTransport.writes ? PageTransport.door() : null;
      return door && { waits: PageTransport.waits, model: PageTransport.model, send: m => door.send(m), listen: PageTransport.hears };
    }
    static hears(f) { PageTransport.firm = f; }
    constructor(door, doc, now) {
      this.door = door || PageTransport.door(); this.doc = doc || root.document; this.now = now || clockNow;
      this.port = { page: true }; this.far = this.held = true; this.near = this.whole = false; this.label = 'radio';
    }
    get seen() { return !(this.doc && this.doc.hidden); }
    open() {
      this.up = this.over = false; this.at = this.looked = this.now();
      this.turned = () => { if (!this.over) this.door.send({ shown: this.seen }); };
      if (this.doc && this.doc.addEventListener) this.doc.addEventListener('visibilitychange', this.turned);
      return new Promise((ok, no) => {
        this.no = no;
        this.door.onmessage = m => this.heard(m, ok);
        const ask = () => this.door.send({ open: true, shown: this.seen });
        this.timer = setInterval(() => (this.up ? this.watch() : ask()), 2000);
        ask();
      });
    }
    // A page that slept hears nothing for a while: only silence between two looks that ran on time counts.
    watch() {
      const t = this.now(), slept = t - this.looked > 5000; this.looked = t;
      if (slept) this.at = t; else if (t - this.at > QUIET) this.lost();
    }
    heard(m, ok) {
      if (m && typeof m === 'object') {
        if ('up' in m) {
          const w = m.writes === true, waits = w && m.waits === true, same = w === PageTransport.writes && waits === PageTransport.waits;
          Object.assign(PageTransport, { writes: w, waits, model: w ? m.model : undefined });
          if (!same && PageTransport.onWrites) PageTransport.onWrites(w);
        }
        else if (m.image || m.update || 'piece' in m) { const f = PageTransport.firm || PageTransport.stray; if (f) f(m); }
      }
      if (m && m.beat) { this.door.send({ got: this.n || 0 }); return; }   // this page is alive; else what it started ends (page.rs, PAGE_SILENT)
      if (this.over) return;
      this.at = this.now();
      if (typeof m === 'string') {
        if (!this.up) return;
        this.n += m.length;   // told now and then: the connector drops pictures for a page that falls behind
        if (this.n - this.told >= 20000) { this.told = this.n; this.door.send({ got: this.n }); }
        const s = atob(m), b = new Uint8Array(s.length);
        for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i);
        if (this.onData) this.onData(b);
      } else if (!m) return;
      else if (m.say) { if (this.onSay) this.onSay(m.say); }
      else if (m.up) {
        const whole = m.whole === true && !m.home;
        this.n = this.told = 0;
        if (this.up) { if (whole !== this.whole) this.lost(); return; }   // other rights: from the start again
        this.up = true; this.near = !m.home; this.whole = whole; this.far = !whole;
        if (this.onWhole) this.onWhole(whole);
        ok();
      }
      else if (m.up === false && this.up) this.lost(m.why);
      else if (m.up === false && m.why && this.onWait) this.onWait(m.why);
    }
    lost(why) {
      if (this.over) return;
      this.why = why || '';
      this.end();
      if (this.onClose) this.onClose('lost');
    }
    write(bytes) {
      if (this.up && !this.over) this.door.send(btoa(String.fromCharCode.apply(null, bytes)));
      return Promise.resolve();
    }
    end() {
      this.over = true; clearInterval(this.timer);
      if (this.doc && this.doc.removeEventListener) this.doc.removeEventListener('visibilitychange', this.turned);
    }
    async close() {
      const waited = !this.up && !this.over;
      this.end();
      if (waited && this.no) this.no(Object.assign(new Error('Closed.'), { closed: true }));
    }
  }

  const plural = (n, one, many) => n + ' ' + (n === 1 ? one : many);
  // The drop counts as one short line, or '' while all are 0 (or the radio sends none).
  function dropsLine(c) {
    if (!c) return '';
    const parts = [];
    if (c.too_big) parts.push(c.too_big + ' too big');
    if (c.bad_crc + c.bad_len) parts.push((c.bad_crc + c.bad_len) + ' damaged');
    if (c.idle_drops) parts.push(c.idle_drops + ' timed out');
    return parts.length ? 'Link drops: ' + parts.join(', ') + '.' : '';
  }
  // What the growth since the last PONG means, in plain words; '' when nothing grew.
  function dropsNews(g) {
    if (!g) return '';
    const out = [], bad = g.bad_crc + g.bad_len;
    if (g.too_big) out.push('The radio held back ' + plural(g.too_big, 'message', 'messages') + ' too big for this page.');
    if (bad) out.push(plural(bad, 'frame', 'frames') + ' arrived damaged: the cable or Bluetooth link is noisy.');
    if (g.idle_drops) out.push(plural(g.idle_drops, 'part frame', 'part frames') + ' timed out.');
    return out.join(' ');
  }

  // CRYPT_STATE and HOP_STATE in plain words for the status line ('' when there is nothing to say).
  const keyHex = id => (id & 0xFFFF).toString(16).toUpperCase().padStart(4, '0');
  function cryptLine(c) {
    if (!c) return '';
    const parts = [c.on ? 'Crypt on, key ' + keyHex(c.id) : 'Crypt off'];
    switch (c.last) {
      case 2: parts.push('heard sealed ' + keyHex(c.last_id) + ', OWN ' + c.last_own); break;
      case 3: parts.push('heard key ' + keyHex(c.last_id) + ', not held'); break;
      case 4: parts.push('heard a failed tag'); break;
      case 5: parts.push('heard a replay, dropped'); break;
      case 6: parts.push('heard clear, dropped (sealed only)'); break;
      case 1: parts.push('heard clear'); break;
      default: break;
    }
    if (c.bad_tags) parts.push(c.bad_tags + (c.bad_tags === 1 ? ' failed tag' : ' failed tags'));
    if (c.replays) parts.push(c.replays + (c.replays === 1 ? ' replay' : ' replays') + ' dropped');
    return parts.join(', ');
  }
  const HOP_TIME = ['no time', 'GPS', "the app's time", 'a sync burst', 'its own clock'];
  function hopLine(h) {
    if (!h) return '';
    if (!h.on) return 'Hop off';
    const parts = ['Hop: ' + (h.synced ? 'synced' : 'no sync'), HOP_TIME[h.time] || 'time source ' + h.time,
      h.rate + ' a second, ' + h.n + ' channels'];
    if (h.refused) parts.push(h.refused + (h.refused === 1 ? ' TX dwell refused' : ' TX dwells refused'));
    return parts.join(', ');
  }

  // The page's line: each of the two only while it is on (look-build-3); its state when off is in Settings.
  const secureLine = (c, h) => [c && c.on ? cryptLine(c) : '', h && h.on ? hopLine(h) : ''].filter(Boolean).join('. ');
  const api = { Emitter, Session, SerialTransport, NativeTransport, PageTransport, dropsLine, dropsNews, cryptLine, hopLine, secureLine, AT_HOME };
  root.OprotoLink = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
