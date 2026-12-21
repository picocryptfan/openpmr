/* The Update the radio section: the radio writes its own firmware, handed the image over this page's link
 * (serial-update.js, docs/serial-update.md). The image checks, the backups and the store are in fwimage.js; this file
 * only draws and asks. A radio whose firmware can't update itself over the cable takes the USB stick update. */
(function () {
  const I = window.PmrImage, S = window.PmrSerial;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  const when = t => new Date(t).toLocaleString();
  let store = null, session = null, builtIn = null, fw = null, fwWhy = '', builtInWhy = '', keptPlan = null;

  const serialOpen = () => !!(session && session.connected);
  const linked = () => serialOpen() && !!window.Oproto && session.access === window.Oproto.Access.CONTROL;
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
  // the kept backups: the newest startable one first, the others, then other radios' (not offered)
  async function drawKept() {
    if (!store) return;
    const plan = I.planBackups(await store.all(), null);
    if (!plan) return;
    const rows = [];
    if (plan.offer) rows.push(row(plan.offer, 'Newest startable backup, the one to keep'));
    for (const r of plan.others) rows.push(row(r, 'Older, or not startable'));
    for (const r of plan.foreign) rows.push(row(r, 'From another radio, not offered for this one'));
    $('dfu-kept').replaceChildren(...rows);
    keptPlan = plan; if (window.pmrFwChoice) window.pmrFwChoice.refresh();
  }
  function fwLine() {
    const s = document.createElement('span');
    if (fw && fw.ok) s.append('Firmware to write: ' + fw.label + (fw === builtIn ? ', which came with this app.' : ' (your file).'));
    else s.append(fwWhy || 'Looking for the firmware that came with this app...');
    if (builtIn && builtIn.ok && fw !== builtIn) {
      const b = document.createElement('button');
      b.type = 'button'; b.textContent = 'Use ' + builtIn.label + ' instead';
      b.addEventListener('click', () => { fw = builtIn; fwWhy = ''; $('dfu-checks').replaceChildren(); update(); });
      s.append(' ', b);
    }
    return s;
  }

  let upd = null, updBusy = false, updStep = 'backup';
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
  // why "Update the radio" is shut, or '' when it isn't
  function startWhy() {
    if (serialReady()) return '';
    if (!upd) return 'Getting the backup store ready...';
    if (!serialOpen()) return 'Connect the radio first (Connect, at the top of the page).';
    return 'The firmware on this radio can\'t update itself over the cable. Put the update on with a USB stick (docs/install.md).';
  }
  function update() {
    const why = startWhy();
    $('dfu-start').disabled = !!why; $('dfu-start').title = why; $('dfu-start-why').textContent = why;
    $('dfu-fw').replaceChildren(fwLine());
    updDraw();
  }
  function updDraw() {
    if (!upd) return;
    const steps = ['backup', 'write', 'done'], k = steps.indexOf(updStep), waiting = upd.waiting();
    for (const n of $('upd-steps').children) { const i = steps.indexOf(n.dataset.step); n.className = i < k ? 'done' : i === k ? 'now' : ''; }
    $('upd-say').textContent = UPD_WORDS[updStep];
    const w = $('upd-write'), c = $('upd-continue');
    const why = !serialOpen() ? 'Connect the radio first (Connect, at the top of the page).' :
      !linked() ? 'The page needs control of the radio first: take control at the top of the page.' :
      !(fw && fw.ok) ? (fwWhy || 'No firmware to write: use another file.') : !upd.backupId ? 'Back up the radio first.' : '';
    w.hidden = waiting || updStep !== 'write'; w.disabled = updBusy || !!why; w.title = why;
    w.textContent = 'Write ' + (fw && fw.ok ? fw.label : 'the firmware');
    c.hidden = !waiting; c.disabled = updBusy || !serialOpen(); c.title = serialOpen() ? '' : 'Connect the radio first (Connect, at the top of the page).';
    $('upd-backup').hidden = waiting || updStep === 'done' || updBusy; $('upd-backup').disabled = updBusy || !serialOpen();
    $('upd-close').disabled = updBusy; $('upd-close').title = updBusy ? 'Wait until the page says it\'s done.' : '';
    $('upd-off').textContent = !w.hidden && why ? why : !c.hidden && c.title ? c.title : '';
  }
  function updShow(open) { $('upd-flow').hidden = !open; $('dfu-start').hidden = open; }
  function updProgress(text, d, t) {
    const p = $('upd-progress');
    p.hidden = false; p.max = t || 1; p.value = d || 0;
    updSay(text + ': ' + Math.round(100 * (d || 0) / (t || 1)) + '%');
  }
  const onStep = p => {
    if (p.total) updProgress(STEP_WORDS[p.step], p.done, p.total);
    else { $('upd-progress').hidden = true; updSay(STEP_WORDS[p.step]); }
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
      updSay('Done. The radio runs ' + (r.release || 'the new firmware') + (r.checked === 'radio' ? ', checked by the radio.' :
        ', and what it runs matches the file.') + (r.matches ? '' : ' Its name isn\'t the one the file gives (' + (fw && fw.release) + ').'));
    } catch (e) { $('upd-progress').hidden = true; updSay(e.message); }
    await drawKept();
  }
  function openSerial() {
    updShow(true);
    if (upd.waiting()) {
      updStep = 'write';
      updSay('An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: press "Continue the update".');
      updDraw();
      return;
    }
    updStep = 'backup'; $('upd-saved').replaceChildren();
    updRun(updBackup);
  }
  $('upd-backup').addEventListener('click', () => updRun(updBackup));
  $('upd-write').addEventListener('click', () => updRun(() => updWrite(() =>
    upd.write(fw.img, onStep, { release: fw.release, model: fw.model, variant: fw.variant }))));
  $('upd-continue').addEventListener('click', () => updRun(() => updWrite(() => upd.resume(onStep))));
  $('upd-close').addEventListener('click', () => { updShow(false); updSay(''); });
  $('dfu-start').addEventListener('click', () => { if (serialReady()) openSerial(); else update(); });

  $('dfu-other').addEventListener('click', ev => { ev.preventDefault(); $('dfu-file').click(); });
  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    if (!f) return;
    const c = I.checkImage(new Uint8Array(await f.arrayBuffer()));
    const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
    if (c.ok && c.info.size === I.APP_END - I.APP_BASE) list.push(li('A backup of sectors 1-9: it goes back with the same ' +
      'checks and the same order as an update.'));
    for (const e of c.errs) list.push(li(e, true));
    $('dfu-checks').replaceChildren(...list);
    if (window.pmrFwChoice) window.pmrFwChoice.picked();
    if (c.ok) { fw = { ok: true, label: f.name, img: c.padded }; fwWhy = ''; }
    else { fw = null; fwWhy = f.name + ' can\'t be written: ' + c.errs.join(' '); $('dfu-details').open = true; }
    ev.target.value = '';
    update();
  });

  // the firmware choice (fwlib-ui.js): what is built in, the kept backups offered for this radio, and the chosen image
  window.pmrFirmware = {
    builtIn: () => builtIn, builtInWhy: () => builtInWhy,
    kept: () => keptPlan ? [keptPlan.offer, ...keptPlan.others].filter(r => r && r.bootable) : [],
    use(c, why) {                                       // never while a step runs: the image is fixed by then
      if (updBusy) return false;
      fw = c && c.ok ? c : null; fwWhy = fw ? '' : (why || 'No firmware to write: use another file.'); update(); return true;
    },
  };

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; s.on('access', update);
      if (upd && upd.waiting() && !updBusy && s.radio && s.radio.release === S.UPDATER) {
        updShow(true); updStep = 'write'; updSay('The radio is waiting for the rest of the update: press "Continue the update".');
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
      const c = await I.checkBuiltIn(I, m, bytes);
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
    upd = new S.SerialUpdate({ store: s, session: () => window.PmrRelink.updateSession(window, session), bluetooth, save: rec => link(rec).click(),
      reconnect: window.PmrRelink.updateReconnect(window) });
    await upd.load();
    await drawKept();                                    // the kept backups survive a closed tab
    if (upd.waiting()) {
      updShow(true); updStep = 'write';
      updSay('An update started ' + when(upd.mark.time) + ' didn\'t finish. The radio is waiting: connect it (Connect, at the ' +
        'top of the page), then press "Continue the update".');
    }
    update();
  });
  update();
})();
