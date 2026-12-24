/* "Put a backup back" in the "Back up the stock radio" section: writes a stock backup back to a radio on the stock
 * firmware (stockrestore.js). Off by default: the section shows only when the page is opened with ?stock-restore in
 * its address, until the device steps in docs/reports/stock-restore.md pass on a stock radio. The port opens as the
 * backup's does (stockbackup.js connectSerial: RTS and DTR low before any byte). The page reads the radio first (the
 * before file, partial) and writes nothing until that file is saved, or the person ticks going on without it, and
 * presses "Write the backup". */
(function () {
  'use strict';
  const B = window.StockBackup, R = window.StockRestore, $ = id => document.getElementById(id);
  if (!B || !R || !$('sr-start')) return;
  const FLAG = /[?&]stock-restore(=1)?(&|$)/;
  if (!FLAG.test((window.location && window.location.search) || '')) return;   // off: the section stays hidden
  $('sr-section').hidden = false;
  const say = t => { $('sr-say').textContent = t; };
  const lines = l => { $('sr-done').textContent = l.join('\n'); $('sr-done').hidden = false; };
  let file = null, busy = false;
  function draw() {
    $('sr-start').disabled = busy || !file;
    $('sr-start').title = file ? '' : 'Open the backup to put back first.';
    $('sr-open').disabled = busy;
  }
  function download(doc, name) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([B.toText(doc)], { type: 'application/json' }));
    a.download = name; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  }
  // Saves through the browser's save dialog where it has one (the page then knows the file was written); else a
  // download, which the page can't confirm. Returns true only for a confirmed save.
  async function store(doc, name) {
    if (typeof window.showSaveFilePicker !== 'function') { download(doc, name); return false; }
    const h = await window.showSaveFilePicker({ suggestedName: name, types: [{ description: 'Stock backup', accept: { 'application/json': ['.json'] } }] });
    const w = await h.createWritable();
    await w.write(B.toText(doc)); await w.close();
    return true;
  }
  // The before file: "Write the backup" stays off until it is saved, or the person ticks going on without it.
  function saveBefore(doc) {
    const stamp = doc.time.slice(0, 16).replace(/[-:]/g, '').replace('T', '-'), name = 'pmr171-stock-before-partial-' + stamp + '.json';
    let saved = false;
    const ui = ['sr-save', 'sr-write', 'sr-cancel', 'sr-goon-row'];
    const drawWrite = () => { $('sr-write').disabled = !(saved || $('sr-goon').checked); };
    say('Read the radio as it is now: a partial file, channels up to the backup\'s highest (' + doc.channels.length + '). ' +
      'Save it, then press "Write the backup".');
    $('sr-goon').checked = false;
    for (const id of ui) $(id).hidden = false;
    drawWrite();
    $('sr-goon').onchange = drawWrite;
    $('sr-save').onclick = async () => {
      try {
        saved = await store(doc, name);
        say(saved ? 'Saved ' + name + '. Press "Write the backup". To go back later, put that file back the same way.'
          : 'Sent ' + name + ' to your Downloads folder. The browser doesn\'t say whether it was saved: check that it is there, ' +
            'then tick the box and press "Write the backup".');
      } catch (e) {
        say('The before file was not saved (' + (e && e.name === 'AbortError' ? 'cancelled' : e.message) + '). Save it again, ' +
          'or tick the box to go on without it.');
      }
      drawWrite();
    };
    return new Promise((resolve, reject) => {
      const end = ok => {
        for (const id of ui) $(id).hidden = true;
        $('sr-write').onclick = null; $('sr-cancel').onclick = null; $('sr-save').onclick = null; $('sr-goon').onchange = null;
        if (ok) { say('Writing...'); resolve(); } else reject(new Error('Cancelled. Nothing was written.'));
      };
      $('sr-write').onclick = () => { if (saved || $('sr-goon').checked) end(true); };
      $('sr-cancel').onclick = () => end(false);
    });
  }
  $('sr-open').addEventListener('click', () => $('sr-file').click());
  $('sr-file').addEventListener('change', async () => {
    const f = $('sr-file').files[0];
    $('sr-file').value = ''; file = null;
    if (f) {
      try {
        const doc = B.openBackup(await f.text());
        R.check(doc);                                       // refused here, before a port is asked for
        file = doc;
        lines(B.summary(file));
        say('Opened ' + f.name + '. Its checksum matches. Press "Put it back" to write it to the radio.');
      } catch (e) { $('sr-done').hidden = true; say(e.message); }
    }
    draw();
  });
  $('sr-start').addEventListener('click', async () => {
    if (!file) return;
    if (!('serial' in navigator)) { say('This browser can\'t open a serial port. Use Chrome or Edge on a computer.'); return; }
    if (!$('sb-txoff').checked) { say('Turn SET › TX-EN off on the radio first, then tick the box above.'); return; }
    let port;
    try { port = await navigator.serial.requestPort({ filters: [B.USB_ID] }); } catch (e) {
      if (e && e.name === 'NotFoundError') say('No radio was picked. The list shows only a PMR-171 connected by its USB-C port.');
      return;
    }
    let conn = null;
    busy = true; draw(); $('sr-progress').hidden = false; $('sr-progress').value = 0;
    say('Checking the radio and reading it as it is now...');
    try {
      try { conn = await B.connectSerial(port); } catch (e) {
        if (e.code === 'lines') throw e;
        throw new Error('The port didn\'t open: ' + e.message + ' If this page is connected to it, disconnect first.');
      }
      const r = await R.restore(conn.link, file, {
        saveBefore,
        progress: p => { $('sr-progress').value = p.done / p.total; if (p.step === 'write') say('Writing and reading back channels: ' + p.done + ' of ' + p.total + '.'); },
      });
      lines(R.summary(r));
      say('Done. The radio was read back after each write and matches the backup, apart from what is listed below.');
    } catch (e) {
      say(e.message);
    } finally {
      if (conn) await conn.close();
      $('sb-txoff').checked = false;                        // TX-EN can come back on at a power-up: ask each time
      busy = false; $('sr-progress').hidden = true; draw();
    }
  });
  draw();
})();
