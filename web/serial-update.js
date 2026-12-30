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
  const PIECE = 30000;   // bytes of an image in one word to Dashboard's connector: 40,000 characters
  const CHUNK = 992, WINDOW = { usb: 16, bluetooth: 4 }, TRIES = 5, UPDATER = 'updater';
  const ST = { IDLE: 0, CONFIRM: 1, REFUSED: 2, ERASING: 3, RECEIVING: 4, CHECKING: 5, VECTORS: 6, DONE: 7, FAILED: 8, WAITING: 9 };
  const WRITER = new Set([ST.ERASING, ST.RECEIVING, ST.CHECKING, ST.VECTORS, ST.DONE, ST.FAILED, ST.WAITING]);
  const HOLDS = new Set([...WRITER].filter(s => s !== ST.FAILED));   // it can carry on; after FAILED it takes only a new UPDATE_BEGIN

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
    10: 'this is a stock firmware file, which the radio takes only through "Go back to the stock firmware"',
  };
  const reasonWords = r => REASON[r] || 'for a reason this page doesn\'t know (' + r + ')';
  // an older layout's page in 10-11 outlives the store in 12-13 when the power goes between the two erases
  const GONE = 'OpenPMR\'s channels, settings and keys on the radio may already be erased, or old settings and keys from an ' +
    'earlier OpenPMR may be back, the TX lock as it was then too: look at them there, and load your saved files if they are ' +
    'gone or old.';
  // the writer has the radio, and sector 1 may be blank: off, only the stick starts it
  const KEEP_ON = 'Leave the radio on and don\'t take its battery out: if it goes off now, it may start only from the USB stick.';
  const TWELVE_V = KEEP_ON + ' Connect 12 V power to its DC input (not the charger jack), then press "Continue the update".';
  // stock: the write was stock mode's; erase: with OpenPMR's store to go too, whose refusal with reason 7 comes after that
  // erase began; updater: the radio's writer answered, not its firmware
  function stateWords(f, stock, erase, updater) {
    const w = plainWords(f, stock, erase, updater);
    // the radio may have erased the store in a try before this one, which the power cut short
    return stock && erase && w.includes('Nothing changed') ? w + ' If an earlier try stopped part-way, ' + GONE : w;
  }
  function plainWords(f, stock, erase, updater) {
    if (f.state === ST.REFUSED && !f.reason) return 'The radio said no, with no reason given: another question may be ' +
      'up on its screen, or this firmware has no writer for an update over the link. Nothing changed.';
    if (f.state === ST.REFUSED && stock && erase && f.reason === 7) return 'The radio\'s flash gave an error while it erased ' +
      'OpenPMR\'s settings and channels in its flash, so they may be gone. The stock firmware wasn\'t written; OpenPMR still runs. ' +
      'Switch the radio off and on (old settings and keys from an earlier OpenPMR may be back then), then try again; if it happens again, use the USB stick.';
    if (f.state === ST.REFUSED && stock && f.reason === 5) return 'The radio said no: it couldn\'t confirm it is a ' +
      'PMR-171. It reads its model from its own memory chip at power-on, and that model wasn\'t read or names another ' +
      'radio. Nothing changed; OpenPMR still runs. To go back to the stock firmware, write the stock file with the USB ' +
      'stick (FW-NEW.bin at power-on, see the install guide), or write your own backup with the ST-Link.';
    if (f.state === ST.REFUSED && stock && updater && f.reason === 6 && f.size) return 'The radio is part-way through another ' +
      'file, so it didn\'t take this one. Pick that file again, or write the stock file with the USB stick (FW-NEW.bin, see ' +
      'the install guide).';
    if (f.state === ST.REFUSED && stock && f.reason === 6) return 'The radio said no: it doesn\'t know this file as a ' +
      'stock release, or it is in its updater, which takes a stock file only after the radio itself asked you and you ' +
      'said yes. Nothing changed. Start OpenPMR and try again, or write the stock file with the USB stick (FW-NEW.bin, ' +
      'see the install guide).';
    if (f.state === ST.REFUSED && updater && f.reason === 4) return 'The radio said no: its battery is too low to write ' +
      'again. ' + TWELVE_V;
    if (f.state === ST.REFUSED) return 'The radio said no: ' + reasonWords(f.reason) + '.';
    if (f.state === ST.FAILED) return 'The update stopped: ' + reasonWords(f.reason) + '. ' + KEEP_ON + ' Press "Continue the update" ' +
      'to write it again from the start; if it stops again, use the USB stick (FW-NEW.bin, see the install guide).';
    if (f.state === ST.IDLE && stock && erase) return 'The radio isn\'t writing the stock firmware. If you said no on its ' +
      'screen, nothing changed. If you said yes and it then lost power, ' + GONE + ' To go back to the stock firmware, pick ' +
      'its file again.';
    if (f.state === ST.IDLE) return 'The update was cancelled on the radio. Nothing changed.';
    return 'The radio is ' + (O.UPD_STATES[f.state] || 'in state ' + f.state) + '.';
  }
  const noFor = st => st.state === ST.REFUSED && st.reason === 4 ? 'battery' : 'file';   // refusal's why
  // What of OpenPMR's goes with the stock firmware: 'all' with the tick; 'settings' for a file past sector 9 on a radio of
  // the older layout (storeHere false), whose settings and keys are in sectors 10-11 and channels in 12-13; else ''
  function stockGoes(image, erase, store) {
    return erase ? 'all' : image.length > SIZE && store === false ? 'settings' : '';
  }
  // what the page asks before the write (store: storeHere's answer)
  const VERSION = 'Take the version your radio had before OpenPMR: one owner\'s radio lost VHF/UHF power and saved settings ' +
    'after moving between stock versions.';
  function stockAsk(image, erase, store) {
    const goes = stockGoes(image, erase, store);
    return 'Write the stock firmware to the radio? It replaces OpenPMR. ' + (goes === 'all' ? 'OpenPMR\'s channels, settings ' +
      'and keys on the radio are erased: save the ones you want first, with the buttons above. If the power goes before the ' +
      'radio says it is done, the erase may not be complete: OpenPMR may then start with old settings and keys from an earlier ' +
      'version, the TX lock as it was then too. Pick the stock file again to finish.' : goes ? 'This file also covers ' +
      'the place where this radio keeps OpenPMR\'s settings and keys, so those are erased even with the box off: save the ' +
      'settings first, with the button above, and note your keys. OpenPMR\'s channels stay on the radio.' : 'OpenPMR\'s ' +
      'channels, settings and keys stay on the radio. Whether a stock version writes over them isn\'t known: save them to files ' +
      'first, with the buttons above. If you put OpenPMR back and it can tell that part of them is gone, it says "STORE MAY BE ' +
      'OLD" or "STORE DAMAGED" when it starts. Someone with a debug probe can read them, the keys too: if you are selling or lending the radio, press Cancel and tick the box first.') +
      ' The stock\'s own channels, settings and calibration stay as they are. ' + VERSION + ' The radio asks for a yes on its own screen, ' +
      'checks the whole file, then restarts into the stock firmware. This page can\'t write to the stock firmware, so the ' +
      'way back to OpenPMR is the USB stick (see the install guide).';
  }
  const STOCK_LOST = 'The link went before the radio said the stock firmware was written. If the radio now starts the ' +
    'stock firmware, it is done: the radio checks the whole image before it restarts. If it switches off at power-on, ' +
    'write the stock file with the USB stick (FW-NEW.bin, see the install guide). The page leaves the port alone until ' +
    'you press Connect. Once the stock firmware has started, press "The stock firmware started" to clear this.';
  const stale = erase => 'The radio runs OpenPMR with no update on the way, so the stock firmware write that didn\'t finish was ' +
    'dropped. ' + (erase ? 'You had asked for the erase: ' + GONE : 'Nothing was written.') + ' To go back to the stock ' +
    'firmware, pick its file again.';
  const WAITING = 'The link to the radio was lost. The radio is waiting with what it has: connect again (Connect, at the ' +
    'top of the page), then press "Continue the update".';

  // kind: 'refused' (nothing on the radio changed), 'waiting' (the radio waits: "Continue the update"), 'stopped'
  // (the radio's writer failed and says why), 'check' (written, but the check after the restart didn't pass)
  class UpdateError extends Error { constructor(msg, kind) { super(msg); this.kind = kind || 'stopped'; } }

  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;
  }
  const hex = b => Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
  async function sha256(b) { return new Uint8Array(await subtle().digest('SHA-256', b)); }
  const same = (a, b) => !!a && !!b && a.length === b.length && a.every((x, i) => x === b[i]);

  // DIAG section 0's last word (docs/protocol.md): not 0, the radio's last start ended in a crash. False when it can't say.
  async function crashed(s) {
    if (!s || !s.connected || !s.has2 || !s.has2(O.Cap2.DIAG)) return false;
    try {
      const d = (await s.request(O.T.DIAG_GET, { section: 0, arg: 0 }, [O.T.DIAG])).data;
      return d.byteLength >= 136 && new DataView(d.buffer, d.byteOffset, d.byteLength).getUint32(132, true) !== 0;
    } catch (e) { return false; }
  }
  // How this radio is updated: 'serial', its own writer over this link (HELLO_ACK bit 28), else 'stick', a USB stick.
  function pathFor(s) { return s && s.connected && s.has(O.Cap.UPDATE) ? 'serial' : 'stick'; }
  // store-v3-2: HELLO_ACK bit 30, the radio's store is CHS2 (an image past sector 9 is to go only to such a radio).
  function storeWords(s) {
    if (!s || !s.connected || !s.radio) return '';
    // fix-6-1 4: going back to an older build and updating again changes settings with no message on the radio
    return s.has(O.Cap.CHS2) ? 'Settings store: CHS2 (settings, key slots and channels in sectors 12 and 13).'
        + ' An older build put on this radio starts from the settings as they were at the first update to CHS2,'
        + ' so a TX lock set since is gone, and what is changed on it is dropped at the next update. Check the TX lock and settings after each.'
      : 'Settings store: the older layout (the radio doesn\'t report CHS2).'
        + ' If this radio has run a CHS2 build before, updating brings back the settings saved on it and drops changes made since. Check the TX lock and settings after.';
  }
  // What storeAsk is to ask about: true the new store is in use; 'shut' it is there, closed or damaged, or the radio can't
  // say (its updater runs); false the older layout.
  function storeHere(s) {
    if (!s || !s.connected || !s.radio) return false;
    return s.has(O.Cap.CHS2) ? true : ((s.radio.caps2 & O.Cap2.STORE) || s.radio.release === UPDATER) ? 'shut' : false;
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
    // layout-11: the radio's updater said no to the update that is waiting (its old settings are where the image goes, a
    // writer that stops at sector 9), and would again: the page lets the person write another file. Not a stock write,
    // and not a low battery, which refuses every file alike. mark.refused: 'size', 'battery' or 'file' (any other reason).
    stuck() { return this.waiting() && !!this.mark.refused && this.mark.refused !== 'battery' && !this.mark.stock; }
    // what a page opened again says of that refusal; '' with none
    refusedWords() {
      if (this.waiting() && !this.mark.stock && this.mark.refused === 'battery') return 'The radio\'s updater refused the ' +
        'update that is waiting: its battery was too low to write. ' + TWELVE_V;
      return this.stuck() ? 'The radio\'s updater refused the update that was waiting. ' + this.other() : '';
    }
    other() { return this.mark.refused === 'size' ? I.OTHER : I.ANOTHER; }
    // the very file it refused
    refusedFile(img) { return this.stuck() && !!img && same(img, this.mark.image); }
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
      const wide = s.has(O.Cap.UPD11), mask = wide ? 0xFFE : ALL, last = wide ? 11 : 9;   // layout-11-2: 1-11 with bit 31
      let held = mask;
      if (s.has(O.Cap.UPDATE)) held = ((await s.request(T.UPDATE_GET, {}, [T.UPDATE_STATE])).held & mask) || mask;   // none held from a running app: read all
      const sectors = [];
      for (let n = 1; n <= last; n++) if (held & (1 << n)) sectors.push(n);
      const most = Math.min(O.UPD_READ_MAX, ((s.radio && s.radio.max_payload) || O.PAYLOAD_MAX) - 4);
      let bytes = new Uint8Array(wide ? I.APP_END_11 - I.APP_BASE : SIZE).fill(0xFF);
      const total = sectors.length * SECTOR;
      let done = 0;
      for (const n of sectors) {
        for (let off = (n - 1) * SECTOR; off < n * SECTOR;) {
          const len = Math.min(most, n * SECTOR - off);
          bytes.set(await this.read(s, off, len), off);
          off += len; done += len;
          if (progress) progress(done, total);
        }
      }
      if (bytes.subarray(SIZE).every(x => x === 0xFF)) bytes = bytes.slice(0, SIZE);   // nothing in 10-11: the size every release reads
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
    // firmware should report), stock and erase (the stock firmware, and OpenPMR's store to go with it), sure and older
    // (the person said yes to modelCheck's and storeAsk's question). progress({ step: confirm, erase, write, check or restart, done, total }).
    async write(img, progress, opts) {
      opts = opts || {};
      if (!this.o.store) throw new UpdateError('This browser\'s storage isn\'t open yet.', 'refused');
      const stuck = this.stuck();                            // the flash is part-written: the backup from before it is the one
      const s00 = this.o.session(), m0 = opts.stock && s00 && s00.connected && s00.radio ? s00.radio.model : null;
      const there = this.o.door ? this.o.door() : null;      // inside Dashboard: what the connector says of the radio
      const c = I.checkImage(img, m0 === null ? undefined : Stock().stockEnd(m0));   // stock: the model's row, else 1-11
      const own = !!there && there.waits && !(s00 && s00.connected);   // its own writer has the radio: nothing there to back up
      if (!this.backupId && !this.noBackup && !stuck && !own) throw new UpdateError('Back up the radio first.', 'refused');
      if (!c.ok) throw new UpdateError('This firmware can\'t be written: ' + c.errs.join('; ') + '.', 'refused');
      const image = c.padded, sha = await sha256(image);
      // every write asks the stock list: a stock image goes only through the stock path, for the connected model
      const k = await Stock().match(image, { known: this.o.known }), s0 = this.o.session(), radio = s0 && s0.connected ? s0.radio : own ? { model: there.model } : null;
      if (opts.stock) {
        if (!k || !radio || k.model !== radio.model) throw new UpdateError('The page writes the stock firmware only from a ' +
          'file it knows as a stock release for the connected radio' + (radio && typeof radio.model === 'number' ? ' (it ' +
          'checks the model the radio reports: model ' + radio.model + ', its model setting)' : '') + '. Nothing was written.', 'refused');
        opts = Object.assign({}, opts, { model: k.model, variant: Stock().NOT_STATED });
      } else if (k) throw new UpdateError('This file is ' + k.name + ', the stock firmware: write it with "Go back to the ' +
        'stock firmware". Nothing was written.', 'refused');
      else {                                                 // the image's model mark; opts.sure: the person said yes to ask
        const other = I.notOurs(image);
        if (other) throw new UpdateError(other + ' Nothing was written.', 'refused');
        const m = I.modelCheck(image, radio ? radio.model : undefined);
        if (m.no) throw new UpdateError(m.no + ' Nothing was written.', 'refused');
        if (m.ask && !opts.sure && (radio || !m.models)) throw new UpdateError(m.ask + ' Nothing was written.', 'refused');
        // store-next-3: an image from before CHS2 on a radio that has it
        const older = I.storeAsk(image, storeHere(s0));
        if (older && !opts.older) throw new UpdateError(older + ' Nothing was written.', 'refused');
      }
      this.job = { image, sha, size: image.length, model: opts.model, variant: opts.variant, release: opts.release, stock: !!opts.stock,
        erase: !!(opts.stock && opts.erase) };
      if (there && s0 && s0.connected && s0.state && s0.state.flags & 1) throw new UpdateError('The radio is sending. Nothing was written.', 'refused');   // the connector asks the radio again, and the radio itself refuses
      if (there) return this.byConnector(progress, radio);
      this.mark = Object.assign({ time: this.now(), backup: stuck ? this.mark.backup : this.backupId, path: 'serial' }, this.job);
      await this.o.store.setMark(this.mark);
      this.ended = false;
      await this.begin(await this.link(), progress);
      return this.drive(progress);
    }
    // ---- inside Dashboard the connector writes, not the page (app/connector/src/firmware.rs) ----
    // The page hands it the image, a finger starts it, and it says how far it is. It keeps its own note and carries on by
    // itself, so no mark is kept here. The start needs a finger of the last second: the image goes over before (prepare).
    word(ms) {
      if (this.said.length) return Promise.resolve(this.said.shift());
      return Promise.race([new Promise(r => { this.wake = r; }), this.o.sleep(ms)]).then(() => this.said.shift() || null);
    }
    async hearing(work, heard) {
      const door = heard || this.o.door();
      if (!door) throw new UpdateError('Dashboard can\'t write the radio\'s firmware now. Nothing was written.', 'refused');
      this.said = [];
      door.listen(m => { this.said.push(m); if (this.wake) this.wake(); });
      try { return await work(door); } finally { door.listen(null); }
    }
    async give(door, j, model) {
      const key = [hex(j.sha), j.stock, j.erase, model].join();
      if (this.given === key) return;
      this.given = '';
      const say = async (m, is) => {
        door.send(m);
        for (;;) {
          const a = await this.word(10000);
          if (a && a.update && a.update.end) throw new UpdateError(a.update.why, a.update.end);
          if (!a) throw new UpdateError('Dashboard didn\'t take the firmware. Nothing was written. Try again.', 'refused');
          if (is(a)) return;
        }
      };
      await say({ image: { size: j.size, sha256: hex(j.sha), model, release: j.release || '', stock: j.stock, erase: j.erase } }, a => a.image);
      for (let n = 0; n * PIECE < j.size; n++) {
        const data = btoa(String.fromCharCode.apply(null, j.image.subarray(n * PIECE, (n + 1) * PIECE)));
        await say({ piece: n, data }, a => a.piece === n);
      }
      this.given = key;
    }
    // the image handed over ahead of the tap; what is wrong with it is said at the tap
    async prepare(img, opts) {
      const s = this.o.session(), c = I.checkImage(img, undefined), there = this.o.door ? this.o.door() : null;
      if (!there || !c.ok) return;
      const j = { image: c.padded, sha: await sha256(c.padded), size: c.padded.length, release: (opts || {}).release, stock: false, erase: false };
      await this.hearing(door => this.give(door, j, s && s.connected && s.radio ? s.radio.model : there.model)).catch(() => {});
    }
    async byConnector(progress, radio) {
      const j = this.job, model = j.stock ? j.model : radio ? radio.model : undefined;
      return this.hearing(async door => {
        await this.give(door, j, model);
        door.send({ write: hex(j.sha) });
        try { return await this.told(progress); } catch (e) {
          this.given = '';                                   // it may have let go of the image: over again, for the next tap
          if (e.kind === 'refused') await this.give(door, j, model).catch(() => {});
          throw e;
        }
      });
    }
    // an update that the connector carries on with, heard by a page that was opened meanwhile; first: its word that told so
    // listen: its words alone; while it writes the radio is away, and `writes` with it, so there is no door to write through
    follow(progress, first, listen) { return this.hearing(() => { this.said.unshift(first); return this.told(progress); }, listen && { listen }); }
    async told(progress) {
      for (;;) {
        const a = await this.word(this.o.linkCapMs), u = a && a.update;
        if (!a) throw new UpdateError('Dashboard says nothing more about the update. ' + WAITING, 'waiting');
        if (!u) continue;
        if (u.end === 'done') { this.given = ''; return { release: (this.job && this.job.release) || (/^The radio runs (.*)\.$/.exec(u.why) || [])[1], matches: true, stock: !!(this.job && this.job.stock) }; }
        if (u.end) throw new UpdateError(u.why, u.end);
        if (progress) progress({ step: u.step, done: u.done, total: u.total, why: u.why });
      }
    }
    // "Continue the update": the same image, at the radio's next offset when its writer holds it, else (it failed, or holds none) begun again
    async resume(progress) {
      await this.load();
      if (!this.waiting()) throw new UpdateError('No update is waiting to carry on.', 'refused');
      const m = this.mark;
      this.job = { image: m.image, sha: m.sha, size: m.size, model: m.model, variant: m.variant, release: m.release, stock: !!m.stock, erase: !!m.erase };
      this.ended = false;
      await this.markEnded(false);
      const s = await this.link();
      if (m.stock && await this.dropStale(s)) throw new UpdateError(stale(m.erase), 'refused');
      this.needState = false;
      await this.ask(s);
      const st = this.st;
      if (!(st && HOLDS.has(st.state) && st.size === this.job.size && same(st.sha256, this.job.sha))) await this.begin(s, progress);
      return this.drive(progress);
    }
    // data bytes a chunk: 992, or less when the radio's HELLO_ACK gives a smaller payload (a multiple of 32)
    chunk(s) { return Math.max(O.UPD_CHUNK_MIN, Math.min(CHUNK, (((s.radio && s.radio.max_payload) || O.PAYLOAD_MAX) - 8) & ~31)); }
    async begin(s, progress) {
      const j = this.job, updater = !!s.radio && s.radio.release === UPDATER;
      // layout-11, an image of ours past sector 9; a stock file has the radio's own question
      const why = s.radio && !j.stock ? I.radioRefusal(j.image, s.radio.caps || 0, updater) : '';
      if (why) throw await this.refusal(s, why + ' Nothing was written.', 'size');
      let st;
      try {
        st = await s.request(T.UPDATE_BEGIN, { size: j.size, sha256: j.sha, model: j.model, variant: j.variant, chunk: this.chunk(s),
          first: j.image.subarray(0, 32), flags: j.stock ? O.UPD_FLAG_STOCK | (j.erase ? O.UPD_FLAG_ERASE : 0) : 0 }, [T.UPDATE_STATE]);
      } catch (e) {
        if (!s.connected) throw new UpdateError(WAITING, 'waiting');
        throw await this.refusal(s, 'The radio didn\'t take the update: ' + e.message + (j.stock ? '. An OpenPMR build from before ' +
          'this way back can\'t do it: update OpenPMR first, or use the USB stick.' : ''));
      }
      this.note(st); // stock: the radio asks for 30 s, then saves or erases its store with nothing answered meanwhile
      this.confirmEnd = this.now() + this.o.confirmMs * (j.stock ? 2 : 1);
      if (st.state === ST.REFUSED && j.stock && st.reason === 6 && updater) {
        this.job = null; this.mark = null; await this.o.store.clearMark();   // its writer never held this file: nothing to continue
        throw new UpdateError(stateWords(st, true, j.erase, true), 'refused');
      }
      if (st.state === ST.REFUSED || st.state === ST.IDLE) {
        const kept = !j.stock && st.state === ST.REFUSED && st.reason === 6 && I.past9(j.size);
        throw await this.refusal(s, kept ? I.KEPT : stateWords(st, j.stock, j.erase, updater), kept ? 'size' : noFor(st));
      }
      if (this.mark && this.mark.refused) { this.mark.refused = false; await this.o.store.setMark(this.mark); }   // taken this time
      if (progress && st.state === ST.CONFIRM) progress({ step: 'confirm' });
    }
    // The radio didn't take the update. From its own firmware: it runs, so its flash is whole and the mark goes. From its
    // updater: the mark stays, noted with why (stuck's words for it), so the page offers another file beside "Continue
    // the update", but for a low battery.
    async refusal(s, words, why) {
      await this.forget(s);
      if (this.mark && !this.mark.stock) { this.mark.refused = why || 'file'; await this.o.store.setMark(this.mark); }
      return new UpdateError(words + (this.stuck() ? (/[.!?]$/.test(words) ? ' ' : '. ') + this.other() : ''), 'refused');
    }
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
              const stock = !!(this.job && this.job.stock);
              await this.forget(s);
              throw new UpdateError(stock ? 'The radio didn\'t start the write of the stock firmware. Look at its screen, ' +
                'then press the button again.' : 'The radio didn\'t start the update, so nothing changed. Press the button again.', 'refused');
            }
            say({ step: 'confirm' });
            break;
          case ST.IDLE: case ST.REFUSED:
            if (this.ended) break;                              // the new firmware, before its HELLO again
            { const j = this.job || {}; throw await this.refusal(s, stateWords(st, !!j.stock, !!j.erase, s.radio && s.radio.release === UPDATER), noFor(st)); }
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
          case ST.FAILED:
            await this.markEnded(false);                        // not written: "Continue the update", never "The stock firmware started"
            throw new UpdateError(stateWords(st), 'stopped');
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

  const api = { CHUNK, WINDOW, TRIES, UPDATER, ST, REASON, reasonWords, stateWords, stockGoes, stockAsk, UpdateError, crashed, pathFor, storeWords, storeHere, SerialUpdate };
  root.PmrSerial = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
