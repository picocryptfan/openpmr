/* The Update firmware section: pick an image, connect to the chip's ROM updater over WebUSB, back up sectors 1-9
 * (kept in this browser and offered as a file), confirm, write with progress, read back, restart. The work and its
 * guards are in dfu.js; this file only draws and asks. */
(function () {
  const D = window.PmrDfu;
  const $ = id => document.getElementById(id);
  const li = (t, bad) => { const e = document.createElement('li'); e.textContent = (bad ? 'Refused: ' : '') + t; return e; };
  let img = null, dfu = null, busy = false, store = null;

  const why = t => { $('dfu-why').textContent = t; };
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
    $('dfu-write').disabled = busy || !dfu || !dfu.backup || !img || !$('dfu-ok').checked;
  }
  function progress(text, done, total) {
    const p = $('dfu-progress');
    p.hidden = false; p.max = total || 1; p.value = done;
    why(text + ': ' + Math.round(100 * done / (total || 1)) + '%');
  }
  function offer(rec, where) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([rec.bytes], { type: 'application/octet-stream' }));
    a.download = rec.name; a.textContent = 'Download ' + rec.name;
    where.replaceChildren(a, document.createTextNode(D.checkImage(rec.bytes).ok ? ' (holds a startable image)' :
      ' (no startable image in it: the vector table is blank or not ours)'));
  }

  $('dfu-file').addEventListener('change', async ev => {
    const f = ev.target.files[0];
    img = null; $('dfu-checks').replaceChildren(); recover(null);
    if (f) {
      const c = D.checkImage(new Uint8Array(await f.arrayBuffer()));
      const list = [li(f.name + ': ' + c.info.size + ' bytes' + (c.ok ? ', sectors 1 to ' + c.info.lastSector : ''))];
      if (c.ok) list.push(li('Stack pointer ' + D.hex(c.info.sp) + ' in RAM; reset vector ' + D.hex(c.info.reset) +
        ' inside the image, Thumb bit set; ends before sector 10.'));
      for (const e of c.errs) list.push(li(e, true));
      $('dfu-checks').replaceChildren(...list);
      if (c.ok) img = c.padded;
      why(c.ok ? (dfu ? 'Image checked. Back up the radio next.' : 'Image checked. Now connect to the updater.') : 'This image is refused.');
    }
    update();
  });

  $('dfu-connect').addEventListener('click', async () => {
    busy = true; update(); recover(null);
    try {
      const dev = await navigator.usb.requestDevice({ filters: [{ vendorId: D.VID, productId: D.PID }] });
      dfu = await new D.Dfu(dev).open();
      why('Connected to the updater: internal flash, 16 sectors of 128 KB. Back up the radio next.');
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
      const rec = { time: Date.now(), name: D.backupName(new Date()), bytes };
      await store.add(rec);
      offer(rec, $('dfu-saved'));
      why('Backup read and kept in this browser' + (store.persistent ? '' : ' until the tab closes (no storage here)') +
        '. Save the file, then tick the box and write.');
    } catch (e) { dfu.backup = null; why('Backup failed: ' + e.message); recover(e); }
    busy = false; update();
  });

  $('dfu-ok').addEventListener('change', update);

  $('dfu-write').addEventListener('click', async () => {
    busy = true; update(); recover(null);
    const names = { erase: 'Erasing sectors', write: 'Writing', verify: 'Reading back', vectors: 'Writing the vector table' };
    try {
      await dfu.write(img, p => progress(names[p.step], p.done, p.total));
      why('Written and read back the same. Restarting the radio.');
      await dfu.leave();
      why('Done: written and read back the same. The radio should now restart through its bootloader into the new ' +
        'image; if it hasn\'t within a minute, turn it off and on.');
      dfu = null;
    } catch (e) { why('Stopped: ' + e.message + '.'); recover(e); }
    busy = false; update();
  });

  if (navigator.usb) navigator.usb.addEventListener('disconnect', ev => {
    if (dfu && ev.device === dfu.dev && !busy) { dfu = null; why('The updater went away. Connect again to go on.'); update(); }
  });
  else why('This browser has no WebUSB, so it can\'t update the radio. Desktop Chrome or Edge, or Chrome on Android, can.');

  D.openStore(window.indexedDB).then(async s => {
    store = s;
    const all = await s.all();
    if (all.length) offer(all[all.length - 1], $('dfu-saved'));      // the last backup survives a closed tab
  });
  update();
})();
