/* The new-firmware notice on the page (the logic is fwnotice.js): app.js calls connected() once a radio's link is up
 * and closed() when it goes; update-ui.js calls wrote() after an update. The setting and the channel sit in the update's
 * "Firmware to write" box. The demo radio is never checked. */
(function () {
  const N = window.PmrFwNotice, L = window.PmrFwLib;
  const $ = id => document.getElementById(id);
  const storage = (() => { try { return window.localStorage; } catch (e) { return null; } })();
  const tokens = L.tokenStore(storage), fx = L.pickFetch(window);
  let shown = null, run = 0;

  function draw(n) {
    shown = n || null;
    $('fw-notice').hidden = !shown;
    if (!shown) return;
    $('fw-notice-text').textContent = shown.text;
    $('fw-notice-notes').href = shown.link;
  }
  async function connected(ack, isDemo) {
    const mine = ++run;
    if (isDemo || window.radioPage || !N.isOn(storage)) { draw(null); return; }
    let n = null;
    try {
      n = await N.check({ storage, fx, token: tokens.get(), now: Date.now(), release: ack && ack.release, list: L.listReleases });
    } catch (e) { n = null; }   // a background check shows nothing when it fails
    if (mine === run) draw(n);
  }
  window.pmrFwNotice = {
    connected,
    closed() { run++; draw(null); },
    wrote(name) { N.wrote(storage, name, Date.now()); },
  };

  $('fw-notice-hide').addEventListener('click', () => { if (shown) N.hide(storage, shown.tag); draw(null); });
  const on = $('fwn-on'), ch = $('fwn-channel');
  on.checked = N.isOn(storage);
  ch.value = N.channel(storage);
  on.addEventListener('change', () => { N.setOn(storage, on.checked); if (!on.checked) draw(null); });
  ch.addEventListener('change', () => { N.setChannel(storage, ch.value); });
})();
