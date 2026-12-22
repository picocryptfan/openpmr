/* The serial update: the radio writes its own firmware, handed the image over the app's own link (docs/serial-update.md
 * §3-§5). Back up over FLASH_READ, write with a window of chunks, carry on after a lost link, check after the restart.
 * Every flash rule (sectors 1-9 only, the image checks, the vector table last, everything read back) is the radio's
 * writer's (firmware/fwwriter); this file sends it the image in order and says in plain words what it answered.
 * test/serial-update.test.js runs it against a fake radio that follows the writer's rules. */
(function (root) {
  'use strict';
  const O = root.Oproto || require('./oproto.js');
  const I = root.PmrImage || require('./fwimage.js');
  const Stock = () => root.PmrStock || require('./stockimage.js');   // loaded after this file in the page
  const T = O.T;
  const SIZE = I.APP_END - I.APP_BASE, SECTOR = I.SECTOR, ALL = 0x3FE;   // sectors 1-9, a bit each
  const CHUNK = 992, WINDOW = { usb: 16, bluetooth: 4 }, TRIES = 5, UPDATER = 'updater';
  const ST = { IDLE: 0, CONFIRM: 1, REFUSED: 2, ERASING: 3, RECEIVING: 4, CHECKING: 5, VECTORS: 6, DONE: 7, FAILED: 8, WAITING: 9 };
  const WRITER = new Set([ST.ERASING, ST.RECEIVING, ST.CHECKING, ST.VECTORS, ST.DONE, ST.FAILED, ST.WAITING]);

  // UPDATE_STATE's reasons (fu_why's codes, then the writer's), as the user reads them
  const REASON = {
    1: 'it is transmitting. Stop transmitting, then try again',
    2: 'a TX request is waiting. Let it go, then try again',
    3: 'its battery is under the low-battery warning level. Charge it, then try again',
    4: 'its battery is too low for an update. Charge it, then try again',
    5: 'this firmware is for another model of radio',
    6: 'the firmware file didn\'t pass the radio\'s checks. Use another file',
    7: 'the radio\'s flash gave an error. Write again; if it happens again, use the USB stick',
    8: 'the firmware didn\'t arrive whole. Write again, or write your backup',
    9: 'its settings weren\'t saved; the update goes on, and changes since the last save are lost',
  };
  const reasonWords = r => REASON[r] || 'for a reason this page doesn\'t know (' + r + ')';
  // stock: the write was stock mode's, whose refusal with reason 7 comes after the store erase began
  function stateWords(f, stock) {
    if (f.state === ST.REFUSED && !f.reason) return 'The radio said no, with no reason given: another question may be ' +
      'up on its screen, or this firmware has no writer for an update over the link. Nothing changed.';
    if (f.state === ST.REFUSED && stock && f.reason === 7) return 'The radio\'s flash gave an error while it erased ' +
      'OpenPMR\'s settings and channels (flash sectors 10-13), so some of them may be gone. The stock firmware wasn\'t ' +
      'written; OpenPMR still runs. Write again; if it happens again, use the USB stick.';
    if (f.state === ST.REFUSED && stock && f.reason === 5) return 'The radio said no: it couldn\'t confirm it is a ' +
      'PMR-171. It reads its model from its own memory chip at power-on, and that model wasn\'t read or names another ' +
      'radio. Nothing changed; OpenPMR still runs. To go back to the stock firmware, write the stock file with the USB ' +
      'stick (FW-NEW.bin at power-on, see the install guide), or write your own backup with the ST-Link.';
    if (f.state === ST.REFUSED) return 'The radio said no: ' + reasonWords(f.reason) + '.';
    if (f.state === ST.FAILED) return 'The update stopped: ' + reasonWords(f.reason) + '.';
    if (f.state === ST.IDLE) return 'The update was cancelled on the radio. Nothing changed.';
    return 'The radio is ' + (O.UPD_STATES[f.state] || 'in state ' + f.state) + '.';
  }
  const STOCK_LOST = 'The link went before the radio said the stock firmware was written. If the radio now starts the ' +
    'stock firmware, it is done: the radio checks the whole image before it restarts. If it switches off at power-on, ' +
    'write the stock file with the USB stick (FW-NEW.bin, see the install guide). The page leaves the port alone until ' +
    'you press Connect. Once the stock firmware has started, press "The stock firmware started" to clear this.';
  const STALE = 'The radio runs OpenPMR with no update on the way, so the stock firmware write that didn\'t finish was ' +
    'dropped. Nothing was written. To go back to the stock firmware, pick its file again.';
  const WAITING = 'The link to the radio was lost. The radio is waiting with what it has: connect again (Connect, at the ' +
    'top of the page), then press "Continue the update".';

  // kind: 'refused' (nothing on the radio changed), 'waiting' (the radio waits: "Continue the update"), 'stopped'
  // (the radio's writer failed and says why), 'check' (written, but the check after the restart didn't pass)
  class UpdateError extends Error { constructor(msg, kind) { super(msg); this.kind = kind || 'stopped'; } }

  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;
  }
  async function sha256(b) { return new Uint8Array(await subtle().digest('SHA-256', b)); }
  const same = (a, b) => !!a && !!b && a.length === b.length && a.every((x, i) => x === b[i]);

  // Which path "Update the radio" takes: the radio's own writer when its HELLO_ACK has bit 28, else the ROM updater.
  function pathFor(s) { return s && s.connected && s.has(O.Cap.UPDATE) ? 'serial' : 'rom'; }
  // Whether the radio answers FLASH_READ (bit 28, or tried once): then the backup needs no ROM updater.
  const readable = new WeakMap();
  async function canRead(s) {
    if (!s || !s.connected) return false;
    if (s.has(O.Cap.UPDATE)) return true;
    if (readable.has(s)) return readable.get(s);
    try {
      const f = await s.request(T.FLASH_READ, { offset: 0, length: 32 }, [T.FLASH_DATA]);
      readable.set(s, f.offset === 0 && f.data.length === 32);
    } catch (e) {
      if (e.code === O.Err.UNKNOWN_TYPE) readable.set(s, false);
      return false;
    }
    return readable.get(s);
  }

  // o: session() (the page's link or null), reconnect() (opens it again, no picker; resolves true when up),
  // bluetooth(session), store (fwimage.js's), save(rec), now(), sleep(ms), and for the tests ackMs, linkCapMs,
  // confirmMs, doneMs, known (stockimage.js's list); hold() (relink.js: no reconnect, rejoin or HELLO to the port).
  class SerialUpdate {
    constructor(o) {
      this.o = Object.assign({ now: () => Date.now(), sleep: ms => new Promise(r => setTimeout(r, ms)), ackMs: 3000,
        linkCapMs: 60000, confirmMs: 45000, doneMs: 120000 }, o);
      this.mark = null; this.backupId = null; this.job = null; this.st = null; this.stN = 0;
      this.cur = null; this.seen = new WeakSet(); this.fresh = new WeakSet(); this.acks = []; this.ackWait = null; this.inflight = [];
    }
    now() { return this.o.now(); }
    async load() { this.mark = this.o.store ? await this.o.store.getMark() : null; return this.mark; }
    // a write started over the link that didn't finish, with its image kept
    waiting() { return !!(this.mark && this.mark.path === 'serial' && this.mark.image); }
    // a write of the stock firmware sent whole, whose end the page didn't see (STOCK_LOST); not a write cut off part-way,
    // whose mark keeps "Continue the update"
    stockWaiting() { return this.waiting() && !!this.mark.stock && !!this.mark.ended; }
    // the person saw the stock firmware start: the radio checked the whole image before it restarted, so the mark
    // goes. Only a stock job's mark: an OpenPMR update's mark stays for "Continue the update".
    async stockStarted() {
      if (!this.stockWaiting()) throw new UpdateError('No write of the stock firmware is waiting.', 'refused');
      this.job = null; this.mark = null; this.ended = false;
      await this.o.store.clearMark();
    }

    note(f) { this.st = f; this.stN++; if (this.stWait) this.stWait(); }
    ack(f) { if (this.ackWait) this.ackWait(f); else this.acks.push(f); }
    attach(s) {
      if (this.cur === s) return;
      this.cur = s; this.acks = []; this.inflight = []; this.needState = true;
      if (this.ended) this.fresh.add(s);
      if (!this.seen.has(s)) {
        this.seen.add(s);
        s.on('updstate', f => { if (this.cur === s) this.note(f); });
        s.on('updack', f => { if (this.cur === s) this.ack(f); });
      }
    }
    // the page's link, opened again by itself if it went; else the radio is left waiting
    async link(capMs) {
      if (this.stockEnded()) {                                  // the stock firmware may run now: no reopen, no HELLO
        const s = this.o.session();
        if (s && s.connected) { this.attach(s); return s; }
        throw new UpdateError(STOCK_LOST, 'check');
      }
      const end = this.now() + (capMs || this.o.linkCapMs);
      for (;;) {
        const s = this.o.session();
        if (s && s.connected) { this.attach(s); return s; }
        if (this.now() >= end) throw new UpdateError(WAITING, 'waiting');
        const up = this.o.reconnect ? await this.o.reconnect().catch(() => false) : false;
        if (!up) await this.o.sleep(1000);
      }
    }
    stockEnded() { return !!(this.job && this.job.stock && this.ended); }
    // a stock job's mark keeps whether its image was sent whole, so a reload knows a finished write from a cut one
    async markEnded(on) {
      if (this.job && this.job.stock && this.mark && !!this.mark.ended !== on) { this.mark.ended = on; await this.o.store.setMark(this.mark); }
    }
    hush() { if (this.job && this.job.stock && this.o.hold) this.o.hold(); }   // before a stock job's UPDATE_END
    async ask(s, size) {
      try { this.note(await s.request(T.UPDATE_GET, size === undefined ? {} : { size }, [T.UPDATE_STATE])); return true; } catch (e) { return false; }
    }
    // a push, or else UPDATE_GET
    async poll(s) {
      const n = this.stN;
      await new Promise(r => { const t = setTimeout(() => { this.stWait = null; r(); }, 500); this.stWait = () => { clearTimeout(t); this.stWait = null; r(); }; });
      if (this.stN === n && s.connected) await this.ask(s);
    }
    async rehello(s) {
      try { await s.rehello(); } catch (e) { return false; }
      if (this.ended) this.fresh.add(s);
      return true;
    }

    // ---- back up: sectors 1-9 over FLASH_READ, the blank ones skipped, into the kept-backup store ----
    async backup(progress) {
      const store = this.o.store, s = this.o.session();
      if (!store) throw new Error('This browser\'s storage isn\'t open yet');
      if (!s || !s.connected) throw new Error('Connect the radio first');
      await this.load();
      if (this.mark && this.mark.stock) await this.dropStale(s);
      if (this.mark) throw new Error('An update didn\'t finish: the backup from before it is the one to keep');
      let held = ALL;
      if (s.has(O.Cap.UPDATE)) held = ((await s.request(T.UPDATE_GET, {}, [T.UPDATE_STATE])).held & ALL) || ALL;   // none held from a running app: read all
      const sectors = [];
      for (let n = 1; n <= 9; n++) if (held & (1 << n)) sectors.push(n);
      const most = Math.min(O.UPD_READ_MAX, ((s.radio && s.radio.max_payload) || O.PAYLOAD_MAX) - 4);
      const bytes = new Uint8Array(SIZE).fill(0xFF), total = sectors.length * SECTOR;
      let done = 0;
      for (const n of sectors) {
        for (let off = (n - 1) * SECTOR; off < n * SECTOR;) {
          const len = Math.min(most, n * SECTOR - off);
          bytes.set(await this.read(s, off, len), off);
          off += len; done += len;
          if (progress) progress(done, total);
        }
      }
      const rec = Object.assign({ time: this.now(), name: I.backupName(new Date(this.now())), bytes, via: 'link' }, I.backupVerdict(bytes, false));
      rec.id = this.backupId = await store.add(rec);
      for (const k of I.pruneBackups(await store.all(), null)) if (k !== rec.id) await store.remove(k);
      if (this.o.save) this.o.save(rec);
      return rec;
    }
    async read(s, offset, length) {
      for (let t = 1; ; t++) {
        try {
          const f = await s.request(T.FLASH_READ, { offset, length }, [T.FLASH_DATA]);
          if (f.offset !== offset || f.data.length !== length) throw new Error('the radio sent other bytes than the ones asked for');
          return f.data;
        } catch (e) {
          if (t >= 3 || e.code || !s.connected) throw e;         // a refusal isn't asked again
        }
      }
    }

    // ---- write: the mark, UPDATE_BEGIN, the radio's 5 s notice, the chunks, UPDATE_END, the restart and its check ----
    // img: checkImage's padded image. opts: model, variant (0xFF when not stated), release (the name the new
    // firmware should report). progress({ step: confirm, erase, write, check or restart, done, total }).
    async write(img, progress, opts) {
      opts = opts || {};
      if (!this.o.store) throw new UpdateError('This browser\'s storage isn\'t open yet.', 'refused');
      if (!this.backupId) throw new UpdateError('Back up the radio first.', 'refused');
      const s00 = this.o.session(), m0 = opts.stock && s00 && s00.connected && s00.radio ? s00.radio.model : null;
      const c = I.checkImage(img, m0 === null ? undefined : Stock().stockEnd(m0));   // stock: the model's row, else 1-9
      if (!c.ok) throw new UpdateError('This firmware can\'t be written: ' + c.errs.join('; ') + '.', 'refused');
      const image = c.padded, sha = await sha256(image);
      // every write asks the stock list: a stock image goes only through the stock path, for the connected model
      const k = await Stock().match(image, { known: this.o.known }), s0 = this.o.session(), radio = s0 && s0.connected ? s0.radio : null;
      if (opts.stock) {
        if (!k || !radio || k.model !== radio.model) throw new UpdateError('The page writes the stock firmware only from a ' +
          'file it knows as a stock release for the connected radio' + (radio && typeof radio.model === 'number' ? ' (it ' +
          'checks the model the radio reports: model ' + radio.model + ', its model setting)' : '') + '. Nothing was written.', 'refused');
        opts = Object.assign({}, opts, { model: k.model, variant: Stock().NOT_STATED });
      } else if (k) throw new UpdateError('This file is ' + k.name + ', the stock firmware: write it with "Go back to the ' +
        'stock firmware". Nothing was written.', 'refused');
      this.job = { image, sha, size: image.length, model: opts.model, variant: opts.variant, release: opts.release, stock: !!opts.stock };
      this.mark = Object.assign({ time: this.now(), backup: this.backupId, path: 'serial' }, this.job);
      await this.o.store.setMark(this.mark);
      this.ended = false;
      await this.begin(await this.link(), progress);
      return this.drive(progress);
    }
    // "Continue the update": the same image, at the radio's next offset when its writer holds it, else begun again
    async resume(progress) {
      await this.load();
      if (!this.waiting()) throw new UpdateError('No update is waiting to carry on.', 'refused');
      const m = this.mark;
      this.job = { image: m.image, sha: m.sha, size: m.size, model: m.model, variant: m.variant, release: m.release, stock: !!m.stock };
      this.ended = false;
      await this.markEnded(false);
      const s = await this.link();
      if (m.stock && await this.dropStale(s)) throw new UpdateError(STALE, 'refused');
      this.needState = false;
      await this.ask(s);
      const st = this.st;
      if (!(st && WRITER.has(st.state) && st.size === this.job.size && same(st.sha256, this.job.sha))) await this.begin(s, progress);
      return this.drive(progress);
    }
    // data bytes a chunk: 992, or less when the radio's HELLO_ACK gives a smaller payload (a multiple of 32)
    chunk(s) { return Math.max(O.UPD_CHUNK_MIN, Math.min(CHUNK, (((s.radio && s.radio.max_payload) || O.PAYLOAD_MAX) - 8) & ~31)); }
    async begin(s, progress) {
      const j = this.job;
      let st;
      try {
        st = await s.request(T.UPDATE_BEGIN, { size: j.size, sha256: j.sha, model: j.model, variant: j.variant, chunk: this.chunk(s),
          first: j.image.subarray(0, 32), flags: j.stock ? O.UPD_FLAG_STOCK : 0 }, [T.UPDATE_STATE]);
      } catch (e) {
        if (!s.connected) throw new UpdateError(WAITING, 'waiting');
        await this.forget(s);
        throw new UpdateError('The radio didn\'t take the update: ' + e.message, 'refused');
      }
      this.note(st); this.confirmEnd = this.now() + this.o.confirmMs;
      if (st.state === ST.REFUSED || st.state === ST.IDLE) { await this.forget(s); throw new UpdateError(stateWords(st, j.stock), 'refused'); }
      if (progress && st.state === ST.CONFIRM) progress({ step: 'confirm' });
    }
    // a refusal from the radio's own firmware: it runs, so its flash is whole and the mark goes
    async forget(s) {
      if (s.radio && s.radio.release === UPDATER) return;
      this.job = null; this.mark = null; await this.o.store.clearMark();
    }
    async drive(progress) {
      const say = p => { if (progress) progress(p); };
      for (;;) {
        // back to the stock firmware: it has no open protocol, so nothing answers after the restart, and the writer's
        // done ends the job (it hashed the image before writing the vectors, and the whole image again after them)
        if (this.job && this.job.stock && this.st && this.st.state === ST.DONE && this.st.size === this.job.size &&
          same(this.st.sha256, this.job.sha)) return this.stockDone();
        let s;
        try { s = await this.link(this.ended ? Math.max(1000, this.doneEnd - this.now()) : 0); } catch (e) {
          if (this.ended && this.job && this.job.stock) throw new UpdateError(STOCK_LOST, 'check');
          throw e;
        }
        if (this.ended && this.fresh.has(s) && s.radio && s.radio.release !== UPDATER) return this.verify(s, say);
        if (this.ended && this.now() > this.doneEnd)
          throw new UpdateError('The radio hasn\'t come back after the update. Turn it off and on, then press Connect.', 'check');
        if (this.needState) { this.needState = false; await this.ask(s); }
        const st = this.st || { state: ST.IDLE };
        if (WRITER.has(st.state) && s.radio && s.radio.release !== UPDATER && !this.ended) { await this.rehello(s); continue; }
        switch (st.state) {
          case ST.CONFIRM:
            if (this.now() > this.confirmEnd) {
              await this.forget(s);
              throw new UpdateError('The radio didn\'t start the update, so nothing changed. Press the button again.', 'refused');
            }
            say({ step: 'confirm' });
            break;
          case ST.IDLE: case ST.REFUSED:
            if (this.ended) break;                              // the new firmware, before its HELLO again
            { const stock = !!(this.job && this.job.stock); await this.forget(s); throw new UpdateError(stateWords(st, stock), 'refused'); }
          case ST.ERASING: say({ step: 'erase', done: st.erased, total: st.to_erase }); break;
          case ST.RECEIVING: case ST.WAITING:
            if (st.size !== this.job.size || !same(st.sha256, this.job.sha)) { await this.begin(s, progress); continue; }
            if (this.ended && st.next < this.job.size) { this.ended = false; await this.markEnded(false); }   // the writer asks for the image again
            if (!this.ended) {
              if (await this.send(s, st.next, say) !== 'sent') continue;
              this.hush();
              s.send(T.UPDATE_END, {});
              this.ended = true; this.doneEnd = this.now() + this.o.doneMs; this.endAt = this.now();
              await this.markEnded(true);
            } else if (st.next >= this.job.size && this.now() - this.endAt > 3000) {   // UPDATE_END lost on the way: again
              s.send(T.UPDATE_END, {}); this.endAt = this.now();
              this.st = Object.assign({}, st, { state: ST.CHECKING });
            }
            say({ step: 'check' });
            break;
          case ST.CHECKING: case ST.VECTORS: say({ step: 'check' }); break;
          case ST.DONE:
            say({ step: 'restart' });
            if (!this.ended) { this.hush(); this.ended = true; this.doneEnd = this.now() + this.o.doneMs; await this.markEnded(true); }
            await this.o.sleep(1500);
            if (s.connected && !this.fresh.has(s) && !this.stockEnded()) await this.rehello(s);   // a link that stayed up (Bluetooth)
            continue;
          case ST.FAILED: throw new UpdateError(stateWords(st), 'stopped');
          default: break;
        }
        await this.poll(s);
      }
    }
    nextAck(ms) {
      if (this.acks.length) return Promise.resolve(this.acks.shift());
      return new Promise(r => {
        const t = setTimeout(() => { this.ackWait = null; r(null); }, ms);
        this.ackWait = a => { clearTimeout(t); this.ackWait = null; r(a); };
      });
    }
    // The chunks from the radio's next offset, a window of them unanswered: 16 on USB, 4 on Bluetooth. A refused one
    // (bad CRC, not the next offset, a flash error) sends again from the offset the radio's ACK names; 5 tries at
    // one offset and it stops. 'sent' once all are written, 'lost' when the link went.
    async send(s, from, say) {
      const img = this.job.image, size = img.length, bt = !!(this.o.bluetooth && this.o.bluetooth(s));
      const win = bt ? WINDOW.bluetooth : WINDOW.usb, tries = new Map();
      let next = from, sent = from;
      this.inflight = []; this.acks = [];
      const again = at => {
        const n = (tries.get(at) || 0) + 1;
        tries.set(at, n);
        if (n >= TRIES) throw new UpdateError('The radio couldn\'t take the firmware at ' + Math.floor(100 * at / size) + '% after ' +
          n + ' tries: the link is too noisy. ' + (bt ? 'Connect the USB cable' : 'Try another USB cable or port') +
          ', then press "Continue the update".', 'waiting');
        for (const x of this.inflight) x.stale = true;
        next = at; sent = at;
      };
      say({ step: 'write', done: next, total: size });
      while (next < size) {
        if (!s.connected || this.cur !== s) return 'lost';
        while (sent < size && this.inflight.length < win) {
          const len = Math.min(this.chunk(s), size - sent);
          if (s.send(T.UPDATE_CHUNK, { offset: sent, data: img.subarray(sent, sent + len) }) < 0) return 'lost';
          this.inflight.push({ offset: sent, stale: false });
          sent += len;
        }
        const a = await this.nextAck(this.o.ackMs);
        if (!a) {                                               // nothing back: the link went, or the answers were lost
          if (!s.connected) return 'lost';
          this.inflight = [];
          again(next);
          continue;
        }
        const e = this.inflight.shift() || { stale: true };
        if (a.status === 0) {
          if (a.next > next) { next = a.next; if (sent < next) sent = next; }
          say({ step: 'write', done: next, total: size });
        } else if (!e.stale) again(a.next);
      }
      return 'sent';
    }
    // the stock firmware: the writer said done; the page can't ask the stock firmware anything
    async stockDone() {
      const name = this.job.release || 'the stock firmware', s = this.o.session();
      this.job = null; this.mark = null; this.ended = false;
      await this.o.store.clearMark();
      if (s && s.connected) await s.close({ bye: false }).catch(() => {});   // a link that stays up (Bluetooth): closed, RTS low
      return { release: name, checked: 'radio', matches: true, stock: true };
    }
    // A stock write's mark while the radio answers as OpenPMR with its writer idle: the stock image isn't on the way
    // (OpenPMR went back by stick, or the write never began), so the mark goes and Continue can't write the stock
    // firmware over it. True when dropped.
    async dropStale(s) {
      if (!this.o.store || !s || !s.connected || !s.radio || s.radio.release === UPDATER) return false;
      await this.load();
      if (!(this.mark && this.mark.stock)) return false;
      if (s.has(O.Cap.UPDATE)) {
        let f = null;
        try { f = await s.request(T.UPDATE_GET, {}, [T.UPDATE_STATE]); } catch (err) { return false; }
        if (f.state !== ST.IDLE) return false;
      }
      this.job = null; this.mark = null; this.ended = false;
      await this.o.store.clearMark();
      return true;
    }
    // the new firmware: its release name, and the hash of what it runs against the file's
    async verify(s, say) {
      say({ step: 'check' });
      const j = this.job, release = (s.radio && s.radio.release) || '';
      let checked = 'page';
      try {
        const st = await s.request(T.UPDATE_GET, { size: j.size }, [T.UPDATE_STATE]);
        if (!same(st.sha256, j.sha)) throw new UpdateError('The radio restarted, but its flash doesn\'t match the firmware that was sent. ' +
          'Write again, or write your backup.', 'check');
      } catch (e) {
        if (e instanceof UpdateError) throw e;
        if (e.code !== O.Err.UNKNOWN_TYPE) throw new UpdateError('The radio restarted, but the page couldn\'t check its flash (' +
          e.message + '). Press Connect, then "Continue the update" to check again.', 'check');
        checked = 'radio';                                      // a firmware without UPDATE_GET: the writer checked it twice
      }
      this.job = null; this.mark = null; this.ended = false;
      await this.o.store.clearMark();
      return { release, checked, matches: !j.release || release === j.release };
    }
  }

  const api = { CHUNK, WINDOW, TRIES, UPDATER, ST, REASON, reasonWords, stateWords, UpdateError, pathFor, canRead, SerialUpdate };
  root.PmrSerial = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
