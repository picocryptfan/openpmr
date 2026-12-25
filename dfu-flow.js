/* The guided cable update, without the page: which step the user is on, which buttons are open and why the others
 * are shut, the check of the firmware that ships with the app, and the work of each step in order. test/dfu.test.js
 * runs it against its mock updater. Every safety rule stays in dfu.js (sectors 1-9 only, the image checks, the
 * vector table last, everything read back); this file only puts the steps in order and refuses them out of order. */
(function (root) {
  'use strict';
  const STEPS = ['restart', 'connect', 'backup', 'write', 'done'];
  const LABEL = { restart: 'Restart the radio into its updater', connect: 'Connect to the updater', backup: 'Back up again',
    write: 'Write and check', done: '' };

  function subtle() {
    if (root.crypto && root.crypto.subtle) return root.crypto.subtle;
    return require('node:crypto').webcrypto.subtle;          // node without a global crypto (the tests)
  }
  async function sha256(bytes) {
    const h = new Uint8Array(await subtle().digest('SHA-256', bytes));
    return Array.from(h, b => b.toString(16).padStart(2, '0')).join('');
  }

  // The firmware in the app's own folder (firmware/manifest.json and the file it names): the manifest's size and
  // SHA-256 first, then dfu.js's image checks. ok only when all pass; img is what dfu.write takes.
  const FILE_NAME = /^[A-Za-z0-9][A-Za-z0-9._-]*\.bin$/;
  function manifestFile(m) { return m && typeof m.file === 'string' && FILE_NAME.test(m.file) ? m.file : null; }
  async function checkBuiltIn(D, m, bytes) {
    if (!m || typeof m.version !== 'string' || !m.version || !Number.isInteger(m.size) || m.size <= 0 ||
        typeof m.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(m.sha256) || !manifestFile(m))
      return { ok: false, errs: ['The description of the firmware that came with this app is incomplete.'], label: null, img: null };
    const label = (typeof m.name === 'string' && m.name ? m.name : 'OpenPMR') + ' ' + m.version;
    const errs = [];
    if (!bytes || bytes.length !== m.size) errs.push('The firmware file that came with this app is ' + (bytes ? bytes.length : 0) +
      ' bytes, not the ' + m.size + ' its description gives.');
    else if (await sha256(bytes) !== m.sha256) errs.push('The firmware file that came with this app is damaged: its checksum doesn\'t match.');
    let c = null;
    if (!errs.length) { c = D.checkImage(bytes); errs.push(...c.errs); }
    const ok = !errs.length && !!c && c.ok;
    return { ok, errs, label, img: ok ? c.padded : null, info: c ? c.info : null,
      release: typeof m.release === 'string' ? m.release : undefined, model: m.model, variant: m.variant };
  }

  // s: usb (WebUSB here), busy, writing, store (the backup store is open), serialOpen (the radio's usual link is up),
  // linked (and the page has control), asked (the radio said yes to restarting into its updater), skipRestart (the
  // user says it is in its updater already), dfu ({ backup, phase } or null), unfinished (a write that didn't finish
  // is marked for this radio), fw ({ ok, label } or null), fwWhy, done.
  function stepOf(s) {
    if (s.done) return 'done';
    if (s.dfu) return s.dfu.backup ? 'write' : 'backup';
    if (s.skipRestart || (s.asked && !s.serialOpen)) return 'connect';
    return 'restart';
  }
  function view(s) {
    const step = stepOf(s);
    const open = { disabled: false, why: '' };
    const shut = why => ({ disabled: true, why });
    const noUsb = 'This browser can\'t reach the radio\'s updater. Use Chrome or Edge on a computer, or Chrome on Android.';
    const wait = s.writing ? 'Writing: wait until the page says it\'s done.' : 'Wait for the step that is running to finish.';
    // layout-11: this updater stops at sector 9; the file stays picked, for the radio's own writer
    const I = root.PmrImage || require('./fwimage.js');
    const tooBig = s.fw && s.fw.ok && s.fw.img && I.past9(s.fw.img.length) ? shut('This firmware is too big for this updater, which writes ' +
      'sectors 1-9 only. Write it over the radio\'s own link or with a USB stick, or use another file.') : null;
    const ask = !s.usb ? shut(noUsb) : s.busy ? shut(wait) : step !== 'restart' ? shut('Done: the radio is past this step.') : tooBig ? tooBig :
      !s.serialOpen ? shut('Connect the radio first (Connect, at the top of the page). If it is in its updater already, ' +
        'press "It\'s in the updater already".') :
      !s.linked ? shut('The page needs control of the radio first: take control at the top of the page.') :
      s.asked ? shut('Waiting: the radio shows a notice for 5 seconds, then restarts. Any key on the radio cancels it.') : open;
    const skip = !s.usb ? shut(noUsb) : s.busy ? shut(wait) : step !== 'restart' ? shut('Done: the radio is past this step.') : open;
    const connect = !s.usb ? shut(noUsb) : s.busy ? shut(wait) : s.dfu ? shut('Connected to the updater.') :
      step === 'restart' ? shut(s.asked ? 'Waiting for the radio to leave its usual link and restart into its updater.' :
        'Restart the radio into its updater first (step 1).') : open;
    const backup = !s.usb ? shut(noUsb) : s.busy ? shut(wait) : !s.dfu ? shut('Connect to the updater first (step 2).') :
      !s.store ? shut('Waiting for this browser\'s storage, where the backup is kept.') :
      s.unfinished ? shut('A write didn\'t finish, so a new backup would only hold part-written flash. The backup from before it is used.') :
      s.dfu.backup ? shut('Backed up.') : open;
    const write = !s.usb ? shut(noUsb) : s.busy ? shut(wait) : !s.dfu ? shut('Connect to the updater first (step 2).') :
      !s.store ? shut('Waiting for this browser\'s storage, where the backup is kept.') :
      !s.dfu.backup ? shut('Back up the radio first (step 3). The page does it by itself once it is connected.') :
      !s.fw || !s.fw.ok ? shut(s.fwWhy || 'No firmware to write: the one that came with this app didn\'t load. Use another file.') :
      tooBig || open;
    const leave = s.writing ? shut('Not while writing: stopping now would leave the radio unable to start.') : s.busy ? shut(wait) :
      s.dfu && s.unfinished ? shut('A write didn\'t finish, so the radio can\'t start from what is on it. Write the update ' +
        'again, or write your backup back with "Use another file".') : open;
    const main = { restart: 'ask', connect: 'connect', backup: 'backup', write: 'write', done: null }[step];
    return { step, number: STEPS.indexOf(step) + 1, main, label: LABEL[step], ask, skip, connect, backup, write, leave };
  }

  // The work of each step. o: usb (navigator.usb or a fake: getDevices, requestDevice), store (dfu.js's store),
  // save(rec) (offers a backup as a file), sleep(ms), now(), dfuOpts (passed to D.Dfu).
  class Flow {
    constructor(D, o) {
      this.D = D;
      this.o = Object.assign({ sleep: ms => new Promise(r => setTimeout(r, ms)), now: () => Date.now() }, o);
      this.dfu = null; this.mark = null; this.kept = []; this.usedBackup = null; this.written = false;
      this.linkBackup = null;   // a backup just taken over the radio's own link (FLASH_READ): no backup through the updater
    }
    get store() { return this.o.store; }
    // the mark belongs to the radio on the cable unless both serial numbers are known and differ
    markHere() {
      const m = this.mark, d = this.dfu;
      return m && !(m.serial && d && d.serial && m.serial !== d.serial) ? m : null;
    }
    async refresh() {
      if (!this.store) return null;
      this.kept = await this.store.all();
      this.mark = await this.store.getMark();
      return this.D.planBackups(this.kept, this.dfu && this.dfu.serial);
    }
    isUpdater(d) { return !!d && d.vendorId === this.D.VID && d.productId === this.D.PID; }
    // an updater this browser has been allowed to use before: no picker needed
    async findUpdater() { return (await this.o.usb.getDevices()).find(d => this.isUpdater(d)) || null; }
    async waitForUpdater(capMs, stop) {
      const end = this.o.now() + capMs;
      for (;;) {
        if (stop && stop()) return null;
        const d = await this.findUpdater();
        if (d) return d;
        if (this.o.now() >= end) return null;                 // gave up: the user can still pick it
        await this.o.sleep(500);
      }
    }
    pick() { return this.o.usb.requestDevice({ filters: [{ vendorId: this.D.VID, productId: this.D.PID }] }); }
    async connect(dev) {
      if (this.dfu) throw new Error('Already connected to the updater.');
      this.usedBackup = null; this.written = false;
      const dfu = await new this.D.Dfu(dev, this.o.dfuOpts).open();
      this.dfu = dfu;
      const plan = await this.refresh();
      const m = this.markHere();
      let before = null;
      if (m) {
        dfu.markUnfinished();                                   // restart refused until a whole write reads back the same
        before = this.kept.find(r => r.id === m.backup && this.D.backupVerdict(r.bytes).bootable) || (plan && plan.offer) || null;
        if (before) { dfu.useKeptBackup(before.bytes); this.usedBackup = before.id; }
      } else if (this.linkBackup && this.D.backupVerdict(this.linkBackup.bytes).bootable) {
        dfu.useKeptBackup(this.linkBackup.bytes); this.usedBackup = this.linkBackup.id;
        return { unfinished: null, before: null, linked: this.linkBackup };
      }
      return { unfinished: m, before };
    }
    async backup(progress) {
      const dfu = this.dfu;
      if (!dfu) throw new Error('Connect to the updater first.');
      if (!this.store) throw new Error('This browser\'s storage isn\'t open yet.');
      if (this.markHere()) throw new Error('A write didn\'t finish: the backup from before it is the one to keep.');
      try {
        const bytes = await dfu.takeBackup(progress);
        const rec = Object.assign({ time: this.o.now(), name: this.D.backupName(new Date(this.o.now())), bytes, serial: dfu.serial },
          this.D.backupVerdict(bytes, false));
        this.usedBackup = await this.store.add(rec);
        for (const id of this.D.pruneBackups(await this.store.all(), this.mark && this.mark.backup))
          if (id !== this.usedBackup) await this.store.remove(id);
        await this.refresh();
        if (this.o.save) this.o.save(rec);                      // to Downloads, with no click
        return rec;
      } catch (e) { dfu.backup = null; throw e; }
    }
    async write(img, progress) {
      const dfu = this.dfu;
      if (!dfu) throw new Error('Connect to the updater first.');
      if (!this.store) throw new Error('This browser\'s storage isn\'t open yet.');
      if (!dfu.backup) throw new Error('Back up the radio first.');
      if (!img) throw new Error('No firmware to write.');
      const k = await (root.PmrStock || require('./stockimage.js')).match(img, { known: this.o.known });
      if (k) throw new Error('This file is ' + k.name + ', the stock firmware: the page writes it only with "Go back to the ' +
        'stock firmware" over the radio\'s own writer, or use the USB stick (FW-NEW.bin, see the install guide)');
      const m = this.markHere();
      await dfu.write(img, progress, {
        // a mark already there keeps pointing at the backup from before the write that never finished
        started: () => this.store.setMark(m || { time: this.o.now(), serial: dfu.serial, backup: this.usedBackup }),
        verified: () => this.store.clearMark(),
      });
      this.mark = null; this.written = true; this.linkBackup = null;
      await dfu.leave();                                        // the radio restarts into the new firmware
      this.dfu = null;
    }
    // restart without writing; refused by dfu.js too while a write that didn't finish is marked
    async leave() {
      if (!this.dfu) return;
      if (this.markHere() || this.dfu.phase !== 'none') throw new Error('A write didn\'t finish: write the update or your backup first.');
      await this.dfu.restart();
      this.dfu = null;
    }
  }

  const api = { STEPS, sha256, manifestFile, checkBuiltIn, stepOf, view, Flow };
  root.PmrFlow = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
