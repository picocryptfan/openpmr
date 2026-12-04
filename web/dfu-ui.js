/* The Update firmware section: pick an image, connect to the chip's ROM updater over WebUSB, back up sectors 1-9
 * (kept in this browser and offered as a file), confirm, write with progress, read back, restart. The work and its
 * guards are in dfu.js; this file only draws and asks. */
(function () {
  const D = window.PmrDfu;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  let img = null, dfu = null, busy = false, store = null, mark = null, kept = [], usedBackup = null, session = null;

  const why = t => { $('dfu-why').textContent = t; };
  // connected to the radio over its usual link, in control (FW_UPDATE needs it)
  const linked = () => !!(session && session.connected && window.Oproto && session.access === window.Oproto.Access.CONTROL);
  const when = t => new Date(t).toLocaleString();
  // the mark belongs to the radio on the cable unless both serial numbers are known and differ
  const markHere = () => mark && !(mark.serial && dfu && dfu.serial && mark.serial !== dfu.serial) ? mark : null;
  function recover(e) {
    const n = $('dfu-recover');
    n.hidden = !e;
    n.textContent = e ? [e.state, e.recover].filter(Boolean).join(' ') : '';
  }
  function update() {
    $('dfu-connect').disabled = busy || !navigator.usb;
    $('dfu-file').disabled = busy;
    $('dfu-backup').disabled = busy || !dfu;
    $('dfu-ok').disabled = busy || !dfu || !dfu.backup;
    if ($('dfu-ok').disabled) $('dfu-ok').checked = false;
    $('dfu-restart').disabled = busy || !dfu || dfu.phase !== 'none' || !!markHere();   // shut until a whole write verifies
    $('dfu-ask').hidden = !(session && session.connected);
    $('dfu-ask').disabled = busy || !linked();      // never while a write shows as in progress
    $('dfu-write').disabled = busy || !store || !dfu || !dfu.backup || !img || !$('dfu-ok').checked;
  }
  function progress(text, done, total) {
    const p = $('dfu-progress');
    p.hidden = false; p.max = total || 1; p.value = done;
    why(text + ': ' + Math.round(100 * done / (total || 1)) + '%');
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
    if (!store) return null;
    kept = await store.all();
    mark = await store.getMark();
    const plan = D.planBackups(kept, dfu && dfu.serial);
    const rows = [];
    if (plan.offer) rows.push(row(plan.offer, 'Newest startable backup, the one to keep'));
    for (const r of plan.others) rows.push(row(r, 'Older, or not startable'));
    for (const r of plan.foreign) rows.push(row(r, 'From another radio, not offered for this one'));
    $('dfu-kept').replaceChildren(...rows);
    return plan;
  }

  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    img = null; $('dfu-checks').replaceChildren(); recover(null);
    if (f) {
      const c = D.checkImage(new Uint8Array(await f.arrayBuffer()));
      const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
      if (c.ok) list.push(li('Stack pointer ' + D.hex(c.info.sp) + ' in RAM; reset vector ' + D.hex(c.info.reset) +
        ' inside the image, Thumb bit set; ends before sector 10.'));
      if (c.ok && c.info.size === D.APP_END - D.APP_BASE) list.push(li('A backup file of sectors 1-9: it goes back with the ' +
        'same checks and the same order as an update (vector table last, all read back).'));
      if (c.ok && c.info.blankTail) list.push(li('The file\'s last ' + c.info.blankTail + ' bytes are blank (0xFF), so ' +
        'sectors 1 to ' + c.info.lastSector + ' are written; of sectors ' + (c.info.lastSector + 1) + ' to 9, those that ' +
        'still hold data on the radio are erased and read back blank, so sectors 1-9 end up equal to the file.'));
      for (const e of c.errs) list.push(li(e, true));
      $('dfu-checks').replaceChildren(...list);
      if (c.ok) img = c.padded;
      why(c.ok ? (dfu ? 'Image checked. Back up the radio next.' : 'Image checked. Now connect to the updater.') : 'This image is refused.');
    }
    update();
  });

  $('dfu-connect').addEventListener('click', async () => {
    busy = true; update(); recover(null); usedBackup = null;
    try {
      const dev = await navigator.usb.requestDevice({ filters: [{ vendorId: D.VID, productId: D.PID }] });
      dfu = await new D.Dfu(dev).open();
      const plan = await drawKept();
      const m = markHere();
      if (m) {
        dfu.markUnfinished();                             // restart refused until a whole write reads back the same
        const before = kept.find(r => r.id === m.backup && D.backupVerdict(r.bytes).bootable) || (plan && plan.offer);
        if (before) { dfu.useKeptBackup(before.bytes); usedBackup = before.id; }
        why('A write started ' + when(m.time) + ' didn\'t finish, so sectors 1-9 are part written. ' + (before ?
          'The backup from before it, ' + before.name + ', is the one to keep: it stands in for a new backup, and a new one ' +
          'would only hold the part-written flash. Save it, then write it back (pick it as the file) or write the update again.' :
          'No startable backup of this radio is kept in this browser: write the backup file you saved, or the update again. ' +
          'If the updater is gone, use the stock file on a USB stick (docs/install.md).'));
      } else {
        why('Connected to the updater: internal flash, 16 sectors of 128 KB' +
          (dfu.serial ? ', serial number ' + dfu.serial : ', no serial number given') + '. Back up the radio next.');
      }
    } catch (e) {
      dfu = null;
      why(e.name === 'NotFoundError' ? 'No updater picked. Is the radio in its updater, with the cable in?' : 'Can\'t use the updater: ' + e.message);
    }
    busy = false; update();
  });

  $('dfu-backup').addEventListener('click', async () => {
    busy = true; update(); recover(null);
    try {
      const bytes = await dfu.takeBackup((d, t) => progress('Reading sectors 1 to 9', d, t));
      const rec = Object.assign({ time: Date.now(), name: D.backupName(new Date()), bytes, serial: dfu.serial },
        D.backupVerdict(bytes, !!markHere()));
      usedBackup = await store.add(rec);
      for (const id of D.pruneBackups(await store.all(), mark && mark.backup)) if (id !== usedBackup) await store.remove(id);
      $('dfu-saved').replaceChildren(link(rec));
      await drawKept();
      why('Backup read and kept in this browser' + (store.persistent ? '' : ' until the tab closes (no storage here)') +
        (rec.bootable ? '' : '; it is not startable (' + rec.why + '), so the page keeps offering the last startable one') +
        '. Save the file, then tick the box and write.');
    } catch (e) { dfu.backup = null; why('Backup failed: ' + e.message); recover(e); }
    busy = false; update();
  });

  $('dfu-ok').addEventListener('change', update);

  $('dfu-write').addEventListener('click', async () => {
    busy = true; update(); recover(null);
    const names = { erase: 'Erasing sectors', write: 'Writing', verify: 'Reading back', vectors: 'Writing the vector table' };
    try {
      const m = markHere();
      await dfu.write(img, p => progress(names[p.step], p.done, p.total), {
        // a mark already there keeps pointing at the backup from before the write that never finished
        started: () => store.setMark(m || { time: Date.now(), serial: dfu.serial, backup: usedBackup }),
        verified: () => store.clearMark(),
      });
      mark = null;
      why('Written and read back the same. Restarting the radio.');
      await dfu.leave();
      why('Done: written and read back the same. The radio should now restart through its bootloader into the new ' +
        'image; if it hasn\'t within a minute, turn it off and on.');
      dfu = null;
    } catch (e) { why('Stopped: ' + e.message + '.'); recover(e); }
    busy = false; update();
  });

  $('dfu-restart').addEventListener('click', async () => {
    busy = true; update(); recover(null);
    try {
      await dfu.restart();
      why('Restart sent; nothing was written. The radio should start as before; if it doesn\'t, turn it off and on.' +
        (markHere() ? ' A write that didn\'t finish is still marked, so its flash may be part written and only the ' +
          'bootloader may start.' : ''));
      dfu = null;
    } catch (e) { why('Stopped: ' + e.message + '.'); recover(e); }
    busy = false; update();
  });

  $('dfu-ask').addEventListener('click', async () => {
    if (busy || !linked()) return;
    $('dfu-ask').disabled = true;
    try { why((await D.askUpdater(session, busy)).words); } catch (e) { why(e.message); }
    update();
  });
  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) { if (views.connected) views.connected(s); session = s; s.on('access', update); update(); },
    closed() { if (views.closed) views.closed(); session = null; update(); },
  });

  if (navigator.usb) navigator.usb.addEventListener('disconnect', ev => {
    if (dfu && ev.device === dfu.dev && !busy) { dfu = null; why('The updater went away. Connect again to go on.'); update(); }
  });
  else why('This browser has no WebUSB, so it can\'t update the radio. Desktop Chrome or Edge, or Chrome on Android, can.');

  D.openStore(window.indexedDB).then(async s => {
    store = s;
    await drawKept();                                    // the kept backups survive a closed tab
    if (dfu && markHere()) dfu.markUnfinished();         // connected before the store opened
    if (mark) why('A write started ' + when(mark.time) + ' didn\'t finish: the radio\'s flash is part written. Keep the ' +
      'startable backup from before it (listed below), then connect and write it back or write the update again.');
    update();
  });
  update();
})();
