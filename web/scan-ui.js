/* The Scan section on the Receive view (ctl-scan): Scan, Skip and Stop as the radio's own scan keys, enabled from
 * SCAN_STATE (0xC0) and cap bit 22, and the scan state shown. Scan and Skip need control; Stop works from any link. */
(function () {
  const O = window.Oproto, S = window.OprotoScan;
  const $ = id => document.getElementById(id);
  let session = null, last = null;
  const has = () => !!(session && session.has(O.Cap.SCAN));
  const say = t => { $('scan-note').textContent = t; };
  function draw() {
    const c = S.controls(has(), last);
    $('scan-start').disabled = !c.start; $('scan-kind').disabled = !c.start;
    $('scan-skip').disabled = !c.skip; $('scan-stop').disabled = !c.stop;
    $('scan-down').disabled = !(c.start || c.skip);
    $('scan-now').textContent = S.summary(last);
  }
  async function act(action) {
    if (!session) return;
    try {
      const f = await S.send(session, has(), last, action, Number($('scan-kind').value), $('scan-down').checked);
      if (f) last = f;
      say('');
    } catch (e) { say(e.message); }
    draw();
  }
  $('scan-start').addEventListener('click', () => act(S.ACT.START));
  $('scan-skip').addEventListener('click', () => act(S.ACT.SKIP));
  $('scan-stop').addEventListener('click', () => act(S.ACT.STOP));

  const views = window.pmrViews || {};
  window.pmrViews = Object.assign({}, views, {
    connected(s) {
      if (views.connected) views.connected(s);
      session = s; last = null; $('scan').hidden = false; say('');
      if (!s.has(O.Cap.SCAN)) { say("This radio doesn't take scans from the app (no scan capability)."); draw(); return; }
      s.on('scan', f => { last = f; draw(); });
      if (s.scan) last = s.scan;
      draw();
    },
    closed() { if (views.closed) views.closed(); session = null; last = null; $('scan').hidden = true; say(''); draw(); },
  });
})();
