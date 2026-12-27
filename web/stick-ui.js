/* "Make an update stick" on the update page, only in the app as its own program (it needs app/src/stick.rs). Lists
 * the removable USB drives, shows the picked one's model, size and layout, and writes the firmware chosen under
 * "Firmware to write" to it as FW-NEW.bin. A format waits for the app's own dialog, which names the drive and which
 * the page can't answer; only its Erase click gives the one-time token the format needs (stick_confirm). */
(function () {
  'use strict';
  const t = window.__TAURI__ && window.__TAURI__.core;
  const $ = id => document.getElementById(id);
  if (!t || !$('stick') || !window.PmrStick) return;
  const S = window.PmrStick;
  let drives = [], picked = null, busy = false, token = null;
  $('stick').hidden = false;

  const say = s => { $('stick-say').textContent = s; };
  function buttons(asking) {
    const o = picked ? S.offer(picked) : null;
    $('stick-write').hidden = !o || !o.button || asking;
    if (o && o.button) $('stick-write').textContent = o.button;
    $('stick-look').disabled = busy;
    $('stick-write').disabled = busy;
    $('stick-list').querySelectorAll('input').forEach(r => { r.disabled = busy; });
  }
  function chosen() {
    const f = window.pmrFirmware && window.pmrFirmware.chosen ? window.pmrFirmware.chosen() : null;
    return f && f.ok && f.img ? f : null;
  }

  async function look() {
    busy = true; picked = null; token = null; buttons(false);
    $('stick-next').hidden = true;
    say('Looking for USB drives...');
    try { drives = await t.invoke('stick_list'); say(S.listSay(drives)); }
    catch (e) { drives = []; say(String(e)); }
    busy = false;
    $('stick-list').replaceChildren(...drives.map((d, i) => {
      const p = document.createElement('p'), l = document.createElement('label'), r = document.createElement('input');
      r.type = 'radio'; r.name = 'stick-drive';
      r.addEventListener('change', () => { picked = drives[i]; token = null; say(S.offer(picked).say); buttons(false); });
      l.append(r, ' ' + S.driveLabel(d));
      p.append(l);
      return p;
    }));
    buttons(false);
  }

  // layout-11: a file over sectors 10-11 may erase an older release's settings, and the stick can't look
  async function sure() {
    const fw = chosen(), ask = fw ? window.PmrImage.stickAsk(fw.img) : '';
    if (!ask) return true;
    const about = () => { const f = chosen(); return [f, f && f.img, picked, busy]; }, was = about();
    if (!(await window.pmrAsk(ask, 'Make the stick'))) return false;
    if (window.pmrAsk.same(was, about())) return true;
    say('Not written: the firmware or the drive picked changed while the question was open. Look at both, then press the button again.');
    return false;
  }

  async function write(format) {
    const fw = chosen();
    if (!fw) { say('No firmware chosen: pick one under "Firmware to write".'); buttons(false); return; }
    const tk = token;
    token = null;
    busy = true; buttons(false);
    say((format ? 'Formatting, then writing ' : 'Writing ') + (fw.label || 'the firmware') + ' to ' + picked.model + '. The desktop may ask for your password.');
    try {
      const done = await t.invoke('stick_make', S.makeArgs(picked, fw.img, format, tk));
      say(done + ' Now, on the radio:');
      $('stick-next').replaceChildren(...S.NEXT_STEPS.map(s => { const li = document.createElement('li'); li.textContent = s; return li; }));
      $('stick-next').hidden = false;
    } catch (e) { say('Not written: ' + e); }
    busy = false; buttons(false);
  }

  $('stick-look').addEventListener('click', look);
  $('stick-write').addEventListener('click', async () => {
    if (!picked || busy) return;
    const o = S.offer(picked);
    if (o.action === 'format') {
      // the app re-checks the drive and asks in its own dialog; only its Erase click gives the format's token
      if (!chosen()) { say('No firmware chosen: pick one under "Firmware to write".'); return; }
      if (!(await sure())) return;
      busy = true; token = null; buttons(false);
      say(S.confirmText(picked) + ' Answer in the window the app opened.');
      t.invoke('stick_confirm', { key: picked.key }).then(tk => {
        token = tk; busy = false; write(true);
      }, e => { busy = false; say(String(e)); buttons(false); });
    }
    else if (o.action === 'write' && await sure()) write(false);
  });
})();
