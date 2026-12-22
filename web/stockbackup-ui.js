/* The "Back up the stock radio" section: reads a radio on the stock firmware into a file (stockbackup.js, read
 * only) and opens a saved file to show what it holds. */
(function () {
  'use strict';
  const B = window.StockBackup, $ = id => document.getElementById(id);
  if (!B || !$('sb-start')) return;
  const say = t => { $('sb-say').textContent = t; };
  const show = b => { $('sb-holds').textContent = B.summary(b).join('\n'); $('sb-holds').hidden = false; };
  function save(doc) {
    const stamp = doc.time.slice(0, 16).replace(/[-:]/g, '').replace('T', '-');
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([B.toText(doc)], { type: 'application/json' }));
    a.download = 'pmr171-stock-backup-' + stamp + '.json'; a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  }
  $('sb-start').addEventListener('click', async () => {
    if (!('serial' in navigator)) { say('This browser can\'t open a serial port. Use Chrome or Edge on a computer.'); return; }
    if (!$('sb-txoff').checked) { say('Turn SET › TX-EN off on the radio first, then tick the box.'); return; }
    let port;
    try { port = await navigator.serial.requestPort({ filters: [B.USB_ID] }); } catch (e) {   // only the radio's USB port
      if (e && e.name === 'NotFoundError') say('No radio was picked. The list shows only a PMR-171 connected by its USB-C port.');
      return;
    }
    let conn = null;
    $('sb-start').disabled = true; $('sb-progress').hidden = false; $('sb-progress').value = 0;
    say('Reading the radio...');
    try {
      try { conn = await B.connectSerial(port); } catch (e) {
        if (e.code === 'lines') throw e;                    // the port did open: its own words only
        throw new Error('The port didn\'t open: ' + e.message + ' If this page is connected to it, disconnect first.');
      }
      const doc = await B.backup(conn.link, {
        stockVersion: $('sb-version').value.trim() || null,
        progress: (n, total) => { $('sb-progress').value = n / total; },
      });
      save(doc); show(doc);
      say('Saved ' + doc.channels.length + ' channels and ' + Object.keys(doc.settings).length + ' settings. The radio was only read.');
    } catch (e) {
      say(e.message);
    } finally {
      if (conn) await conn.close();
      $('sb-txoff').checked = false;                        // TX-EN can come back on at a power-up: ask each time
      $('sb-start').disabled = false; $('sb-progress').hidden = true;
    }
  });
  $('sb-open').addEventListener('click', () => $('sb-file').click());
  $('sb-file').addEventListener('change', async () => {
    const f = $('sb-file').files[0];
    if (!f) return;
    try { show(B.openBackup(await f.text())); say('Opened ' + f.name + '. Its checksum matches.'); } catch (e) { $('sb-holds').hidden = true; say(e.message); }
    $('sb-file').value = '';
  });
})();
