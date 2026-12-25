/* The Scan section of the Receive view (ctl-scan): Scan, Skip and Stop as the radio's own scan keys, and the scan as
 * SCAN_STATE (0xD9) gives it, whoever started it. Scan and Skip need control; Stop works without it. */
(function () {
  const O = window.Oproto, S = window.OprotoScan;
  const $ = id => document.getElementById(id);
  let session = null, last = null;
  const has = () => !!(session && session.has(O.Cap.SCAN));
  const mine = () => !!(session && session.access === O.Access.CONTROL);
  const say = t => { $('scan-note').textContent = t; };
  function draw() {
    const c = S.controls(has(), last);
    $('scan-start').disabled = $('scan-kind').disabled = !(c.start && mine());
    $('scan-skip').disabled = !(c.skip && mine()); $('scan-stop').disabled = !c.stop;
    $('scan-dir').disabled = !((c.start || c.skip) && mine());
    $('scan-now').textContent = S.summary(last);
  }
  async function act(action) {   // the answer comes in as the radio's pushes do, by the session's scan event
    if (!session) return;
    try { await S.send(session, has(), last, action, Number($('scan-kind').value), $('scan-dir').value === '1'); say(''); }
    catch (e) { say(S.why(e, action)); }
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
      if (!has()) { say(S.NO_SCAN); draw(); return; }
      s.on('scan', f => { last = f; draw(); }).on('access', draw);
      if (s.scan) last = s.scan;
      draw();
    },
    closed() { if (views.closed) views.closed(); session = null; last = null; $('scan').hidden = true; say(''); draw(); },
  });
})();
