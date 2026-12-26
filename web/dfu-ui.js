/* The Update the radio section: one guided flow behind one button. Restart into the updater, connect to it, back up
 * (by itself), write and check, done (the page connects to the radio again by itself). The order and the reasons a
 * button is shut are in dfu-flow.js, the work and its guards in dfu.js; this file only draws and asks. */
(function () {
  const D = window.PmrDfu, F = window.PmrFlow, S = window.PmrSerial;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  const when = t => new Date(t).toLocaleString();
  let flow = null, store = null, session = null, builtIn = null, fw = null, fwWhy = '', builtInWhy = '', keptPlan = null;
  let busy = false, writing = false, asked = false, skipRestart = false, done = false, searching = false, askTimer = null;

  const say = t => { $('dfu-why').textContent = t; };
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
  const dfu = () => flow && flow.dfu;
  function state() {
    const d = dfu();
    return { usb: !!navigator.usb, busy, writing, store: !!store, serialOpen: serialOpen(), linked: linked(), asked, skipRestart,
      dfu: d ? { backup: d.backup, phase: d.phase } : null, unfinished: !!(flow && flow.markHere()), fw, fwWhy, done };
  }
  function recover(e) {
    const n = $('dfu-recover');
    n.hidden = !e;
    n.textContent = e ? [e.state, e.recover].filter(Boolean).join(' ') : '';
  }
  function button(id, b, label) {
    const n = $(id);
    n.disabled = b.disabled; n.title = b.why;
    if (label) n.textContent = label;
  }
  const WORDS = {
    restart: 'Step 1 of 4. With the radio connected here and in control, press the button. The radio shows a notice ' +
      'for 5 seconds, then leaves this page\'s link and restarts into its updater. Any key on the radio cancels it.',
    connect: 'Step 2 of 4. Press "Connect to the updater". The first time, a window opens: pick "DFU in FS Mode" in it, ' +
      'then Connect. After that the page finds it by itself.',
    backup: 'Step 3 of 4. The page is backing up what is on the radio. The backup is kept in this browser and saved ' +
      'to your Downloads folder.',
    write: 'Step 4 of 4. Keep the cable in and the radio on until the page says it\'s done.',
    done: 'Done. The radio restarts into the new firmware, and this page connects to it again by itself.',
  };
  let lastModel;                                             // the last connected radio's, for the ROM updater, which can't say
  function update() {
    if (session && session.connected && session.radio) lastModel = session.radio.model;
    const v = F.view(state());
    for (const n of $('dfu-steps').children) {
      const k = F.STEPS.indexOf(n.dataset.step) + 1;
      n.className = k < v.number ? 'done' : k === v.number ? 'now' : '';
      if (k === v.number) n.setAttribute('aria-current', 'step'); else n.removeAttribute('aria-current');
    }
    $('dfu-say').textContent = WORDS[v.step];
    button('dfu-ask', v.ask); button('dfu-skip', v.skip); button('dfu-connect', v.connect); button('dfu-backup', v.backup);
    button('dfu-write', v.write, 'Write ' + (fw && fw.ok ? fw.label : 'the firmware') + ' and check it');
    button('dfu-leave', v.leave, done ? 'Close' : 'Leave without writing');
    $('dfu-ask').hidden = $('dfu-skip').hidden = v.step !== 'restart';
    $('dfu-connect').hidden = v.step !== 'connect';
    $('dfu-backup').hidden = v.step !== 'backup';
    $('dfu-write').hidden = v.step !== 'write';
    const main = v.main && v[v.main];
    $('dfu-off').textContent = main && main.disabled ? main.why : '';
    $('dfu-leave-why').textContent = v.leave.disabled ? v.leave.why : '';
    const serial = serialReady();
    $('dfu-start').disabled = !serial && (!navigator.usb || !flow);
    $('dfu-start').title = serial || navigator.usb ? '' : v.ask.why;
    $('dfu-start-why').textContent = serial || navigator.usb ? '' : v.ask.why;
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
      b.addEventListener('click', () => { if (busy || writing || updBusy) return; fw = builtIn; fwWhy = ''; $('dfu-checks').replaceChildren(); update(); });
      s.append(' ', b);
    }
    return s;
  }
  function progress(text, d, t) {
    const p = $('dfu-progress');
    p.hidden = false; p.max = t || 1; p.value = d;
    say(text + ': ' + Math.round(100 * d / (t || 1)) + '%');
  }
  function link(rec) {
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
    if (!flow) return;
    const plan = await flow.refresh();
    if (!plan) return;
    const rows = [];
    if (plan.offer) rows.push(row(plan.offer, 'Newest startable backup, the one to keep'));
    for (const r of plan.others) rows.push(row(r, 'Older, or not startable'));
    for (const r of plan.foreign) rows.push(row(r, 'From another radio, not offered for this one'));
    $('dfu-kept').replaceChildren(...rows);
    keptPlan = plan; if (window.pmrFwChoice) window.pmrFwChoice.refresh();
  }
  function show(open) { $('dfu-flow').hidden = !open; $('dfu-start').hidden = open; if (open) $('upd-flow').hidden = true; }
  function reset() {
    asked = skipRestart = done = false; clearTimeout(askTimer);
    $('dfu-progress').hidden = true; recover(null);
  }
  async function run(work) {
    busy = true; update();
    try { await work(); } finally { busy = false; writing = false; update(); }
  }

  // the radio comes back on its usual link after a restart: try quietly for up to 90 s (relink.js), then say why
  async function reconnect() {
    if (!window.pmrApp) return;   // the app's bridge or Web Serial: pmrApp.reconnect() knows which
    if (await window.PmrRelink.comeBack({ reconnect: () => window.pmrApp.reconnect(), open: serialOpen })) return;
    const why = window.pmrApp.why ? window.pmrApp.why() : '';
    if (!serialOpen()) say('The radio hasn\'t come back on its usual link. Turn it off and on, then press Connect at the top of the page.' +
      (why ? ' The last try: ' + why : ''));
  }

  async function connectTo(dev) {
    recover(null);
    try {
      const r = await flow.connect(dev);
      await drawKept();
      if (r.unfinished) {
        $('dfu-details').open = true;
        say('A write started ' + when(r.unfinished.time) + ' didn\'t finish, so the radio can\'t start yet. ' + (r.before ?
          'The backup from before it, ' + r.before.name + ', is kept (under Details). Write the update again, or write ' +
          'that backup back with "Use another file".' :
          'No backup of this radio is kept in this browser: write the update again, or the backup file you saved.'));
        return;
      }
      if (r.linked) { say('Connected to the updater. The backup taken over the radio\'s link is the one kept.'); return; }
      say('Connected to the updater.');
    } catch (e) { flow.dfu = null; say('Couldn\'t use the updater: ' + e.message); return; }
    await backup();
  }
  async function backup() {
    recover(null);
    try {
      const rec = await flow.backup((d, t) => progress('Backing up', d, t));
      $('dfu-saved').replaceChildren(link(rec));
      $('dfu-progress').hidden = true;
      say('Backed up: ' + rec.name + ' is in your Downloads folder and kept in this browser' +
        (store.persistent ? '' : ' until the tab closes') + (rec.bootable ? '' : ' (not startable: ' + rec.why + ')') + '.');
      await drawKept();
    } catch (e) { say('The backup failed: ' + e.message + '. Press "Back up again".'); recover(e); }
  }
  // after the radio says yes: wait for its usual link to go, then for an updater this browser knows
  async function search() {
    if (searching || dfu() || !flow) return;
    searching = true;
    try {
      const dev = await flow.waitForUpdater(60000, () => !!dfu() || (!asked && !skipRestart) || busy);
      if (dev && !dfu() && !busy) await run(() => connectTo(dev));
    } finally { searching = false; }
  }

  // ---- the serial update: the radio's own writer, over this page's link (serial-update.js) ----
  let upd = null, updBusy = false, updStep = 'backup', stockFw = null;
  const serialPath = () => S.pathFor(session) === 'serial';
  const serialReady = () => !!upd && (serialPath() || (upd.waiting() && serialOpen()));
  const bluetooth = s => { const p = s && s.t && s.t.port, i = p && p.getInfo ? p.getInfo() : null; return !!i && !i.usbVendorId; };
  const updSay = t => { $('upd-why').textContent = t; };
  const UPD_WORDS = {
    backup: 'Step 1 of 3. The page is backing up what is on the radio. The backup is kept in this browser and saved ' +
      'to your Downloads folder.',
    write: 'Step 2 of 3. Keep the radio on and connected until the page says it\'s done.',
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
    const why = !serialOpen() ? 'Connect the radio first (Connect, at the top of the page).' :
      !linked() ? 'The page needs control of the radio first: take control at the top of the page.' :
      !(fw && fw.ok) ? (fwWhy || 'No firmware to write: use another file.') : stuck ? (upd.refusedFile(fw.img) ? 'The radio refused this firmware: choose another one under "Firmware to write".' : '') :
      !upd.backupId && !upd.noBackup ? 'Back up the radio first.' : '';
    w.hidden = (waiting && !stuck) || updStep !== 'write'; w.disabled = updBusy || !!why; w.title = why;
    w.textContent = 'Write ' + (fw && fw.ok ? fw.label : 'the firmware');
    $('upd-stock-seen').hidden = !upd.stockWaiting(); $('upd-stock-seen').disabled = updBusy;
    c.hidden = !waiting; c.disabled = updBusy || !serialOpen(); c.title = serialOpen() ? '' : 'Connect the radio first (Connect, at the top of the page).';
    $('upd-backup').hidden = waiting || updStep === 'done' || updBusy; $('upd-backup').disabled = updBusy || !serialOpen();
    $('upd-close').disabled = updBusy; $('upd-close').title = updBusy ? 'Wait until the page says it\'s done.' : '';
    $('upd-off').textContent = !w.hidden && why ? why : !c.hidden && c.title ? c.title : '';
    stockDraw();
  }
  function updShow(open) { $('upd-flow').hidden = !open; $('dfu-start').hidden = open; if (open) $('dfu-flow').hidden = true; }
  function updProgress(text, d, t) {
    const p = $('upd-progress');
    p.hidden = false; p.max = t || 1; p.value = d || 0;
    updSay(text + ': ' + Math.round(100 * (d || 0) / (t || 1)) + '%');
  }
  const onStep = p => {
    if (p.total) updProgress(STEP_WORDS[p.step], p.done, p.total);
    else { $('upd-progress').hidden = true; updSay(p.step === 'confirm' && upd.job && upd.job.stock ? STOCK_CONFIRM : STEP_WORDS[p.step]); }
  };
  async function updRun(work) { updBusy = true; updDraw(); try { await work(); } finally { updBusy = false; update(); } }
  async function updBackup() {
    try {
      const rec = await upd.backup((d, t) => updProgress('Backing up', d, t));
      $('upd-saved').replaceChildren(link(rec)); $('upd-progress').hidden = true; updStep = 'write';
      updSay('Backed up: ' + rec.name + ' is in your Downloads folder and kept in this browser' +
        (store.persistent ? '' : ' until the tab closes') + (rec.bootable ? '' : ' (not startable: ' + rec.why + ')') + '.');
      await drawKept();
    } catch (e) { $('upd-progress').hidden = true; updSay('The backup failed: ' + e.message + '. Press "Back up again".'); }
  }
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
    reset(); updShow(true);
    if (upd.waiting()) {
      updStep = 'write';
      updSay(upd.refusedWords() || 'An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: press "Continue the update".');
      updDraw();
      return;
    }
    updStep = 'backup'; $('upd-saved').replaceChildren(); upd.noBackup = false;
    updRun(async () => {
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
    if (!(await modelSure(fw.img, session && session.radio ? session.radio.model : undefined, updSay, updAbout))) return;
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
    'this page, so the page closed the link and leaves the port alone until you press Connect. OpenPMR never writes the ' +
    'flash sector where the stock keeps its channels and settings (an ST-Link install may have).';
  function stockDraw() {
    const b = $('upd-stock-write');
    const why = !serialOpen() ? 'Connect the radio first (Connect, at the top of the page).' :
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

  $('dfu-start').addEventListener('click', async () => {
    if (serialReady()) { openSerial(); return; }
    reset(); show(true); update();
    // a radio that answers FLASH_READ backs up over its own link: no backup through the updater
    if (upd && store && flow && !flow.mark && !flow.linkBackup && linked() && await S.canRead(session)) await run(async () => {
      try {
        const rec = await upd.backup((d, t) => progress('Backing up over the radio\'s link', d, t));
        flow.linkBackup = rec; $('dfu-saved').replaceChildren(link(rec)); $('dfu-progress').hidden = true;
        say('Backed up: ' + rec.name + ' is in your Downloads folder. Now restart the radio into its updater (step 1).');
        await drawKept();
      } catch (e) {
        $('dfu-progress').hidden = true;
        say('The backup over the radio\'s link didn\'t work (' + e.message + '), so the page backs up through the updater instead.');
      }
    });
  });

  $('dfu-ask').addEventListener('click', () => run(async () => {
    recover(null);
    try {
      const r = await D.askUpdater(session, writing);
      say(r.words);
      if (r.ok) {
        asked = true;
        clearTimeout(askTimer);
        askTimer = setTimeout(() => { if (asked && serialOpen()) { asked = false; say('The radio didn\'t restart: a key on it ' +
          'cancelled the update, or it couldn\'t go ahead. Press the button again.'); update(); } }, 15000);
      }
    } catch (e) { say(e.message); }
  }));

  $('dfu-skip').addEventListener('click', () => { skipRestart = true; say('Looking for the updater...'); update(); search(); });

  $('dfu-connect').addEventListener('click', () => run(async () => {
    let dev;
    try { dev = await flow.pick(); } catch (e) {
      say(e.name === 'NotFoundError' ? 'Nothing picked. Is the radio in its updater, with the cable in? Pick "DFU in FS Mode".' :
        'Couldn\'t open the list: ' + e.message);
      return;
    }
    await connectTo(dev);
  }));

  $('dfu-backup').addEventListener('click', () => run(backup));

  const dfuAbout = () => [fw, fw && fw.img, dfu(), lastModel, busy, writing, F.view(state()).write.disabled];
  $('dfu-write').addEventListener('click', async () => { if (!(await modelSure(fw.img, lastModel, say, dfuAbout))) return;
    const older = window.PmrImage.storeAsk(fw.img, 'shut');   // the ROM's updater can't say what the store is
    if (older && !(await sure(dfuAbout, say, older, 'Write the older firmware'))) return;
    writing = true; run(async () => {
    recover(null);
    const names = { erase: 'Erasing', write: 'Writing', verify: 'Checking', vectors: 'Writing the start of the firmware' };
    try {
      await flow.write(fw.img, p => progress(names[p.step], p.done, p.total));
      done = true; $('dfu-progress').hidden = true;
      if (window.pmrFwNotice) window.pmrFwNotice.wrote(fw.release || fw.version || null);
      say('Written and checked. The radio is restarting into ' + fw.label + '.');
    } catch (e) {
      if (flow.written) { done = true; say('Written and checked, but the restart didn\'t go: turn the radio off and on.'); }
      else { say('Stopped: ' + e.message + '.'); recover(e); }
    }
    await drawKept();
  }).then(() => { if (done) reconnect(); }); });

  $('dfu-leave').addEventListener('click', () => run(async () => {
    const wasIn = !!dfu();
    try { await flow.leave(); } catch (e) { say('Stopped: ' + e.message + '.'); recover(e); return; }
    reset(); show(false);
    say(wasIn ? 'Nothing was written. The radio restarts as it was; if it doesn\'t within a minute, turn it off and on.' : '');
    if (wasIn) reconnect();
  }));

  $('dfu-other').addEventListener('click', ev => { ev.preventDefault(); $('dfu-file').click(); });
  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    ev.target.value = '';   // clear first, so picking the same file again later still fires a change
    if (!f) return;
    if (busy || writing || updBusy) return;   // the image is fixed once a step runs, as pmrFirmware.use guards
    const bytes = new Uint8Array(await f.arrayBuffer());
    const c = window.PmrImage.checkFile(bytes);
    const stock = c.ok && window.PmrStock ? await window.PmrStock.match(c.padded) : null;   // only through the stock path
    if (busy || writing || updBusy) return;   // a step may have started during the awaits above: the page and the image stay its own
    const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
    if (c.ok && c.info.size === D.APP_END - D.APP_BASE) list.push(li('A backup of sectors 1-9: it goes back with the same ' +
      'checks and the same order as an update.'));
    for (const e of c.errs) list.push(li(e, true));
    $('dfu-checks').replaceChildren(...list);
    if (window.pmrFwChoice) window.pmrFwChoice.picked();
    if (c.ok && !stock) { fw = { ok: true, label: f.name, img: c.padded }; fwWhy = ''; }
    else { fw = null; fwWhy = f.name + ' can\'t be written: ' + (stock ? 'it is ' + stock.name + ', the stock firmware. Use "Go back ' +
      'to the stock firmware" under the serial update, or the USB stick.' : c.errs.join(' ')); $('dfu-details').open = true; }
    if (upd && upd.stuck()) updShow(true); else show(true);   // another file for the update the updater refused
    update();
  });

  // the firmware choice (fwlib-ui.js): what is built in, the kept backups offered for this radio, and the chosen image
  window.pmrFirmware = {
    builtIn: () => builtIn, builtInWhy: () => builtInWhy, chosen: () => fw,   // chosen: the image the update stick gets too
    kept: () => keptPlan ? [keptPlan.offer, ...keptPlan.others].filter(r => r && r.bootable) : [],
    use(c, why) {                                       // never while a step runs: the image is fixed by then
      if (busy || writing || updBusy) return false;
      fw = c && c.ok ? c : null; fwWhy = fw ? '' : (why || 'No firmware to write: use another file.'); update(); return true;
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
      if (asked) { say('The radio left its link. Waiting for its updater...'); search(); }
    },
  });

  if (navigator.usb) navigator.usb.addEventListener('disconnect', ev => {
    const d = dfu();
    if (d && ev.device === d.dev && !busy) { flow.dfu = null; say('The updater went away. Connect again to go on.'); update(); }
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
      const file = F.manifestFile(m);
      const bytes = file ? await builtInFile(file).catch(() => null) : null;
      const c = await F.checkBuiltIn(D, m, bytes);
      if (c.ok) { builtIn = c; if (!fw) fw = c; }
      else { builtInWhy = c.errs.join(' '); if (!fw) fwWhy = builtInWhy + ' Use another file.'; }
    } catch (e) {
      builtInWhy = 'No firmware came with this copy of the app.';
      if (!fw) fwWhy = builtInWhy + ' Use another file.';
    }
    update();
    if (window.pmrFwChoice) window.pmrFwChoice.refresh();
  })();

  D.openStore(window.indexedDB).then(async s => {
    store = s;
    flow = new F.Flow(D, { usb: navigator.usb, store: s, save: rec => link(rec).click() });
    upd = new S.SerialUpdate({ store: s, session: () => window.PmrRelink.updateSession(window, session), bluetooth, save: rec => link(rec).click(),
      reconnect: window.PmrRelink.updateReconnect(window), hold: () => window.PmrRelink.hold() });
    await upd.load();
    await drawKept();                                    // the kept backups survive a closed tab
    if (upd.waiting()) {
      updShow(true); updStep = 'write';
      updSay(upd.refusedWords() || 'An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: connect it (Connect, at the ' +
        'top of the page), then press "Continue the update".');
    } else if (flow.mark) {
      show(true); $('dfu-details').open = true; skipRestart = true;
      say('A write started ' + when(flow.mark.time) + ' didn\'t finish, so the radio may start only its updater. Its ' +
        'backup from before is kept (under Details). With the radio in its updater (see Details), connect and write the ' +
        'update again.');
    }
    update();
  });
  update();
})();
