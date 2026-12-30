/* The Update the radio section: the radio's own writer puts the firmware on, over this page's link: back up (by itself),
 * write and check, done (serial-update.js has the work and its guards). With no radio connected, or one whose firmware
 * can't do that, the page says so and shows the USB stick's steps. This file only draws and asks. */
(function () {
  const I = window.PmrImage, S = window.PmrSerial;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  const when = t => new Date(t).toLocaleString();
  // Inside Dashboard the connector has the radio and writes its firmware: far() is what it says of that, null when it can't
  // now. waits(): the radio's own writer is there and no firmware, so nothing connects and there is nothing to back up.
  const P = window.OprotoLink.PageTransport, inDash = P.supported(), far = () => (inDash ? P.firmware() : null);
  const waits = () => { const f = far(); return !!f && f.waits === true && !serialOpen(); };
  const files = () => !inDash || window.radioPage.files === true;
  const CONNECT = inDash ? 'Wait until Dashboard has the radio on this computer\'s cable.' : 'Connect the radio first (Connect, at the top of the page).';
  let store = null, session = null, builtIn = null, fw = null, fwWhy = '', builtInWhy = '', keptPlan = null;

  // ask.js's question; a yes counts only while what about() lists (the file, the radio, the choices) is as when it was asked
  const MOVED = 'Nothing was written: the file, the radio or a choice changed while the question was open. Look at them, then press the button again.';
  async function sure(about, tell, words, yes, title, moved) {
    const was = about();
    if (!(await window.pmrAsk(words, yes, title))) return false;
    if (window.pmrAsk.same(was, about())) return true;
    tell(moved || MOVED);
    return false;
  }
  // the image's model mark against the radio: false when it is another model's (said through tell) or the person says no
  async function modelSure(img, model, tell, about) {
    const m = window.PmrImage.modelCheck(img, model);
    if (m.no) { tell(m.no + ' Nothing was written.'); return false; }
    return !m.ask || sure(about, tell, m.ask, 'Write this firmware');
  }
  const serialOpen = () => !!(session && session.connected);
  const linked = () => serialOpen() && !!window.Oproto && session.access === window.Oproto.Access.CONTROL;
  // An update that an older version of this app began another way and that didn't finish, still noted in this browser
  const oldMark = () => !!(upd && upd.mark && upd.mark.path !== 'serial');
  // why "Update the radio" is shut; '' when it is open
  function startWhy() {
    if (serialReady() || (upd && waits())) return '';
    if (!upd) return 'Opening this browser\'s storage, where the backup is kept...';
    if (serialOpen() && session.t && session.t.label === 'demo radio') return 'This is the demo radio, so there is nothing to update. ' +
      'Press Disconnect, then connect your own radio.';
    if (inDash && !serialOpen()) return CONNECT;
    if (serialOpen()) return 'The firmware on this radio is too old to be updated over the cable. Use a USB stick this time: the steps ' +
      'are below. After that, updates go over the cable.';
    return (oldMark() ? 'An update started ' + when(upd.mark.time) + ' didn\'t finish, so the radio may not start. If it doesn\'t, use a ' +
      'USB stick: the steps are below, and the backup from before is under Details. If it does, ' : '') + (oldMark() ? 'connect' : 'Connect') +
      ' the radio first (press Connect radio). A radio on the stock firmware can\'t connect to this app: use a USB stick, with ' +
      'the steps below.';
  }
  function startDraw() {
    const why = startWhy();
    $('dfu-start').disabled = !!why; $('dfu-start').title = why; $('dfu-start-why').textContent = why;
    $('upd-stick').hidden = inDash || !why || !upd || !$('upd-flow').hidden;
  }
  function update() {
    startDraw();
    $('dfu-fw').replaceChildren(fwLine());
    updDraw();
  }
  function fwLine() {
    const s = document.createElement('span');
    if (fw && fw.ok) s.append('Firmware to write: ' + fw.label + (fw === builtIn ? ', which came with this app.' : ' (your file).'));
    else s.append(fwWhy || 'Looking for the firmware that came with this app...');
    if (builtIn && builtIn.ok && fw !== builtIn) {
      const b = document.createElement('button');
      b.type = 'button'; b.textContent = 'Use ' + builtIn.label + ' instead';
      b.addEventListener('click', () => { if (updBusy) return; fw = builtIn; fwWhy = ''; $('dfu-checks').replaceChildren(); update(); });
      s.append(' ', b);
    }
    return s;
  }
  function link(rec) {
    if (!files()) return rec.name;
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([rec.bytes], { type: 'application/octet-stream' }));
    a.download = rec.name; a.textContent = 'Download ' + rec.name;
    return a;
  }
  function row(rec, lead) {
    const e = document.createElement('li');
    e.append(lead + ': ', link(rec), ' (' + when(rec.time) + '; ' + (rec.bootable ? 'startable' : 'not startable: ' + rec.why) +
      (rec.serial ? '; radio ' + rec.serial : '') + ')');
    return e;
  }
  // the kept backups: the newest startable one of this radio first, its others, then other radios' (not offered)
  async function drawKept() {
    if (!store) return;
    const plan = I.planBackups(await store.all());
    const rows = [];
    if (plan.offer) rows.push(row(plan.offer, 'Newest startable backup, the one to keep'));
    for (const r of plan.others) rows.push(row(r, 'Older, or not startable'));
    for (const r of plan.foreign) rows.push(row(r, 'From another radio, not offered for this one'));
    $('dfu-kept').replaceChildren(...rows);
    keptPlan = plan; if (window.pmrFwChoice) window.pmrFwChoice.refresh();
  }
  // ---- the serial update: the radio's own writer, over this page's link (serial-update.js) ----
  let upd = null, updBusy = false, updStep = 'backup', stockFw = null;
  const serialPath = () => S.pathFor(session) === 'serial';
  const serialReady = () => !!upd && (serialPath() || (upd.waiting() && serialOpen()));
  const bluetooth = s => { const p = s && s.t && s.t.port, i = p && p.getInfo ? p.getInfo() : null; return !!i && !i.usbVendorId; };
  const updSay = t => { $('upd-why').textContent = t; };
  const UPD_WORDS = {
    backup: 'Step 1 of 3. The page is backing up what is on the radio. The backup is kept in this ' + (inDash ? 'page. If ' +
      'Dashboard can save files, it asks where to put a copy.' : 'browser and saved to your Downloads folder.'),
    write: 'Step 2 of 3. ' + (inDash ? 'Leave the radio on until the page says it\'s done. The update goes on if you close the ' +
      'page or Dashboard, and carries on by itself when the cable is back.' : 'Keep the radio on and connected until the page says it\'s done.'),
    done: 'Step 3 of 3. Done.',
  };
  const STEP_WORDS = { confirm: 'The radio shows a notice for 5 seconds, then the update starts. Any key on the radio cancels it.',
    erase: 'Erasing the old firmware', write: 'Writing', check: 'The radio is checking the new firmware.',
    restart: 'The radio is restarting into the new firmware. The page connects to it again by itself.' };
  function updDraw() {
    if (!upd) return;
    const steps = ['backup', 'write', 'done'], k = steps.indexOf(updStep), waiting = upd.waiting(), stuck = upd.stuck();
    for (const n of $('upd-steps').children) { const i = steps.indexOf(n.dataset.step); n.className = i < k ? 'done' : i === k ? 'now' : ''; }
    $('upd-say').textContent = UPD_WORDS[updStep];
    $('upd-store').textContent = S.storeWords(session);
    const w = $('upd-write'), c = $('upd-continue');
    const own = waits(), why = !serialOpen() && !own ? CONNECT :
      !linked() && !own ? 'The page needs control of the radio first: take control at the top of the page.' :
      !(fw && fw.ok) ? (fwWhy || 'No firmware to write: use another file.') : stuck ? (upd.refusedFile(fw.img) ? 'The radio refused this firmware: choose another one under "Firmware to write".' : '') :
      !upd.backupId && !upd.noBackup && !own ? 'Back up the radio first.' : '';
    w.hidden = (waiting && !stuck) || updStep !== 'write'; w.disabled = updBusy || !!why; w.title = why;
    w.textContent = 'Write ' + (fw && fw.ok ? fw.label : 'the firmware');
    $('upd-stock-seen').hidden = !upd.stockWaiting(); $('upd-stock-seen').disabled = updBusy;
    c.hidden = !waiting; c.disabled = updBusy || !serialOpen(); c.title = serialOpen() ? '' : CONNECT;
    $('upd-backup').hidden = waiting || own || updStep === 'done' || updBusy; $('upd-backup').disabled = updBusy || !serialOpen();
    $('upd-close').disabled = updBusy; $('upd-close').title = updBusy ? 'Wait until the page says it\'s done.' : '';
    $('upd-off').textContent = !w.hidden && why ? why : !c.hidden && c.title ? c.title : '';
    stockDraw();
  }
  function updShow(open) { $('upd-flow').hidden = !open; $('dfu-start').hidden = open; startDraw(); if (inDash) window.PmrNav.writer(undefined, open); }
  function updProgress(text, d, t) {
    const p = $('upd-progress');
    p.hidden = false; p.max = t || 1; p.value = d || 0;
    updSay(text + ': ' + Math.round(100 * (d || 0) / (t || 1)) + '%');
  }
  const onStep = p => {
    if (p.why) { $('upd-progress').hidden = true; updSay(p.why); }
    else if (p.total) updProgress(STEP_WORDS[p.step], p.done, p.total);
    else { $('upd-progress').hidden = true; updSay(p.step === 'confirm' && upd.job && upd.job.stock ? STOCK_CONFIRM : STEP_WORDS[p.step]); }
  };
  async function updRun(work) { updBusy = true; updDraw(); try { await work(); } finally { updBusy = false; update(); } }
  async function updBackup() {
    try {
      const rec = await upd.backup((d, t) => updProgress('Backing up', d, t));
      $('upd-saved').replaceChildren(link(rec)); $('upd-progress').hidden = true; updStep = 'write';
      updSay('Backed up: ' + rec.name + (inDash ? ' is kept in this page' : ' is in your Downloads folder and kept in this browser') +
        (store.persistent ? '' : inDash ? ' until it closes' : ' until the tab closes') + (rec.bootable ? '' : ' (not startable: ' + rec.why + ')') + '.');
      await drawKept();
      await handOver();
    } catch (e) { $('upd-progress').hidden = true; updSay('The backup failed: ' + e.message + '. Press "Back up again".'); }
  }
  // Inside Dashboard the image goes to the connector ahead of the tap, for the start has to come within a second of it
  async function handOver() { if (far() && fw && fw.ok) await upd.prepare(fw.img, { release: fw.release }); }
  const another = () => { if (far() && upd && updStep === 'write' && !updBusy && !$('upd-flow').hidden) updRun(handOver); };
  async function updWrite(go) {
    try {
      const r = await go();
      updStep = 'done'; $('upd-progress').hidden = true;
      // the stock firmware names no OpenPMR release, so writing it clears the name this app last wrote
      if (window.pmrFwNotice) window.pmrFwNotice.wrote(r.stock ? null : (r.release || (fw && (fw.release || fw.version)) || null));
      updSay(r.stock ? STOCK_DONE : 'Done. The radio runs ' + (r.release || 'the new firmware') + (r.checked === 'radio' ? ', checked by the radio.' :
        ', and what it runs matches the file.') + (r.matches ? '' : ' Its name isn\'t the one the file gives (' + (fw && fw.release) + ').'));
    } catch (e) { $('upd-progress').hidden = true; updSay(e.message); }
    await drawKept();
  }
  function openSerial() {
    updShow(true);
    if (upd.waiting()) {
      updStep = 'write';
      updSay(upd.refusedWords() || 'An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: press "Continue the update".');
      updDraw();
      return;
    }
    updStep = 'backup'; $('upd-saved').replaceChildren(); upd.noBackup = false;
    if (waits()) {
      updStep = 'write'; updSay('The radio waits for a firmware, so there is nothing to back up. Write one now.');
      updRun(handOver);
      return;
    }
    updRun(async () => {
      // the radio has started and its own writer takes the whole firmware: the older app's unfinished update is over
      if (oldMark()) { await store.clearMark(); await upd.load(); }
      // a firmware that crashed may not run long enough for a backup: straight to the write
      if (!(await S.crashed(session))) { await updBackup(); return; }
      upd.noBackup = true; updStep = 'write';
      updSay('The radio\'s last start ended in a crash, so the page skips the backup: write the firmware now. "Back up again" still makes one.');
    });
  }
  $('upd-backup').addEventListener('click', () => updRun(updBackup));
  // what a write's question is about: the file, the radio on this link and what it keeps, control, and where the update stands
  const updAbout = () => [fw, fw && fw.img, session, session && session.radio ? session.radio.model : undefined, S.storeHere(session), linked(),
    updBusy, updStep, !!upd.waiting(), upd.backupId];
  $('upd-write').addEventListener('click', async () => {
    const own = waits() ? far() : null, there = own || (session && session.radio);
    if (!(await modelSure(fw.img, there ? there.model : undefined, updSay, updAbout))) return;
    const older = window.PmrImage.storeAsk(fw.img, S.storeHere(session));
    if (older && !(await sure(updAbout, updSay, older, 'Write the older firmware'))) return;
    updRun(() => updWrite(() => upd.write(fw.img, onStep, { release: fw.release, model: fw.model, variant: fw.variant, sure: true, older: !!older })));
  });
  $('upd-continue').addEventListener('click', () => updRun(() => updWrite(() => upd.resume(onStep))));
  $('upd-close').addEventListener('click', () => { updShow(false); updSay(''); });
  $('upd-stock-seen').addEventListener('click', async () => {
    const about = () => [session, upd.mark, upd.stockWaiting(), updBusy];
    if (!(await sure(about, updSay, 'Has the radio started the stock firmware? Only then is the write done. If it switches off at ' +
      'power-on instead, press Cancel and write the stock file with the USB stick (see the install guide).', 'It started: mark it done', 'Is the write done?',
      'Not marked done: the link or the update changed while the question was open.'))) return;
    updRun(async () => {
      try { await upd.stockStarted(); updStep = 'done'; updSay(STOCK_DONE); } catch (e) { updSay(e.message); }
    });
  });

  // ---- back to the stock firmware: the maker's file, recognised by stockimage.js, written by the same writer ----
  const STOCK_CONFIRM = 'The radio asks on its own screen: press \u25B6 on it for yes within 30 seconds. Any other key, or no ' +
    'answer, means no, and nothing changes.';
  const STOCK_DONE = 'Done. The radio checked the stock firmware and restarted into it. The stock firmware doesn\'t answer ' +
    'this page, so ' + (inDash ? 'nothing shows here until the radio runs OpenPMR again' : 'the page closed the link and leaves the port alone until you press Connect') + '. OpenPMR never writes the ' +
    'flash sector where the stock keeps its channels and settings (an ST-Link install may have).';
  function stockDraw() {
    const b = $('upd-stock-write');
    const why = !serialOpen() ? CONNECT :
      !linked() ? 'The page needs control of the radio first: take control at the top of the page.' :
      !(stockFw && stockFw.ok) ? 'Pick the stock firmware file first.' : !upd.backupId ? 'Back up the radio first.' :
      upd.waiting() ? 'Finish the update that is waiting first.' : '';
    b.disabled = updBusy || !!why || updStep !== 'write'; b.title = why;
    $('upd-stock-erase').disabled = updBusy;
  }
  $('upd-stock-file').addEventListener('change', async ev => {
    const f = ev.target.files && ev.target.files[0];
    stockFw = null; $('upd-stock-why').textContent = '';
    if (f) {
      const r = await window.PmrStock.recognise(new Uint8Array(await f.arrayBuffer()), session && session.radio);
      stockFw = r.ok ? r : null;
      $('upd-stock-why').textContent = r.ok ? f.name + ' is ' + r.name + ' (' + r.image.length + ' bytes).' : f.name + ': ' + r.why;
    }
    updDraw();
  });
  // what the tick erases, saved with the same buttons as on the Channels and Settings pages
  for (const [id, from, where] of [['upd-stock-ch', 'ch-backup', 'Channels'], ['upd-stock-set', 'set-backup', 'Settings']])
    $(id).addEventListener('click', () => {
      const b = $(from);
      if (b.disabled) { $('upd-stock-why').textContent = 'The page hasn\'t read them from the radio yet: open ' + where + ', let it read, then come back.'; return; }
      b.click();
    });
  $('upd-stock-write').addEventListener('click', async () => {
    const s = stockFw, erase = $('upd-stock-erase').checked;
    const about = () => [stockFw, $('upd-stock-erase').checked, ...updAbout()];
    if (!s || !(await sure(about, updSay, S.stockAsk(s.image, erase, S.storeHere(session)), erase ? 'Erase and write the stock firmware' : 'Write the stock firmware'))) return;
    updRun(() => updWrite(() => upd.write(s.image, onStep, { model: s.model, variant: s.variant, release: s.name, stock: true, erase })));
  });

  $('dfu-start').addEventListener('click', () => { if (serialReady() || (upd && waits())) openSerial(); });   // waits: no session, as the radio is in its own writer

  $('dfu-other').addEventListener('click', ev => { ev.preventDefault(); $('dfu-file').click(); });
  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    ev.target.value = '';   // clear first, so picking the same file again later still fires a change
    if (!f) return;
    if (updBusy) return;   // the image is fixed once a step runs, as pmrFirmware.use guards
    const bytes = new Uint8Array(await f.arrayBuffer());
    const c = window.PmrImage.checkFile(bytes);
    const stock = c.ok && window.PmrStock ? await window.PmrStock.match(c.padded) : null;   // only through the stock path
    if (updBusy) return;   // a step may have started during the awaits above: the page and the image stay its own
    const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
    if (c.ok && c.info.size === I.APP_END - I.APP_BASE) list.push(li('A backup of sectors 1-9: it goes back with the same ' +
      'checks and the same order as an update.'));
    for (const e of c.errs) list.push(li(e, true));
    $('dfu-checks').replaceChildren(...list);
    if (window.pmrFwChoice) window.pmrFwChoice.picked();
    if (c.ok && !stock) { fw = { ok: true, label: f.name, img: c.padded }; fwWhy = ''; }
    else { fw = null; fwWhy = f.name + ' can\'t be written: ' + (stock ? 'it is ' + stock.name + ', the stock firmware. Use "Go back ' +
      'to the stock firmware" in the update\'s steps, or a USB stick.' : c.errs.join(' ')); $('dfu-details').open = true; }
    if (upd && upd.stuck()) updShow(true);   // another file for the update the updater refused
    update(); another();
  });

  // the firmware choice (fwlib-ui.js): what is built in, the kept backups offered for this radio, and the chosen image
  window.pmrFirmware = {
    builtIn: () => builtIn, builtInWhy: () => builtInWhy, chosen: () => fw,   // chosen: the image the update stick gets too
    kept: () => keptPlan ? [keptPlan.offer, ...keptPlan.others].filter(r => r && r.bootable) : [],
    use(c, why) {                                       // never while a step runs: the image is fixed by then
      if (updBusy) return false;
      fw = c && c.ok ? c : null; fwWhy = fw ? '' : (why || 'No firmware to write: use another file.'); update(); another(); return true;
    },
  };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; s.on('access', update);
      if (upd && upd.waiting() && !updBusy && s.radio && s.radio.release === S.UPDATER) {
        updShow(true); updStep = 'write'; updSay(upd.refusedWords() || 'The radio is waiting for the rest of the update: press "Continue the update".');
      }
      update();
    },
    closed() {
      if (views.closed) views.closed();
      session = null; update();
    },
  });

  // the firmware that came with the app: firmware/manifest.json and the file it names, next to index.html. In the app
  // as its own program the app hands them over: its Linux webview can't fetch() the page's own files (6 Dec 2026).
  async function builtInFile(name) {
    const t = window.__TAURI__ && window.__TAURI__.core;
    if (t) return new Uint8Array(await t.invoke('builtin_firmware', { name }));
    if (location.protocol === 'file:') throw new Error('opened from disk');   // no fetch there; the start scripts serve it
    const r = await fetch('firmware/' + name, { cache: 'no-store' });
    if (!r.ok) throw new Error('none');
    return new Uint8Array(await r.arrayBuffer());
  }
  (async () => {
    try {
      const m = JSON.parse(new TextDecoder().decode(await builtInFile('manifest.json')));
      const file = I.manifestFile(m);
      const bytes = file ? await builtInFile(file).catch(() => null) : null;
      const c = await I.checkBuiltIn(m, bytes);
      if (c.ok) { builtIn = c; if (!fw) fw = c; }
      else { builtInWhy = c.errs.join(' '); if (!fw) fwWhy = builtInWhy + ' Use another file.'; }
    } catch (e) {
      builtInWhy = 'No firmware came with this copy of the app.';
      if (!fw) fwWhy = builtInWhy + ' Use another file.';
    }
    update();
    if (window.pmrFwChoice) window.pmrFwChoice.refresh();
  })();

  I.openStore(window.indexedDB).then(async s => {
    store = s;
    upd = new S.SerialUpdate({ store: s, session: () => window.PmrRelink.updateSession(window, session), bluetooth, save: rec => { if (files()) link(rec).click(); },
      reconnect: window.PmrRelink.updateReconnect(window), hold: () => window.PmrRelink.hold(), door: () => P.firmware() });
    const wrote = P.onWrites;
    P.onWrites = on => { if (wrote) wrote(on); update(); };
    // inside Dashboard: the connector carries on with an update that this page didn't start, or left
    P.stray = m => { if (m.update && m.update.step && !updBusy) { updShow(true); updStep = 'write'; upd.job = null; updRun(() => updWrite(() => upd.follow(onStep, m, P.hears))); } };
    await upd.load();
    await drawKept();                                    // the kept backups survive a closed tab
    if (upd.waiting()) {
      updShow(true); updStep = 'write';
      updSay(upd.refusedWords() || 'An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: connect it (Connect, at the ' +
        'top of the page), then press "Continue the update".');
    } else if (oldMark()) $('dfu-details').open = true;   // the backup from before it
    update();
  });
  update();
})();
