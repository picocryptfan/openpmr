/* The update stick, made by the app (app/src/stick.rs does the drive work): the words the page shows for each drive,
 * the confirmation a format needs, and what to do next on the radio (docs/install.md). Pure, so test/stick.test.js
 * runs it without a window. The app lists only removable USB drives; the page offers only what the app's plan says:
 * "write" (the layout fits), "format" (only after a confirmation naming the drive and what is on it), "never". */
(function (root) {
  'use strict';

  // drives are sold in decimal gigabytes, so the size reads as on the box
  function sizeText(bytes) {
    const b = Number(bytes) || 0;
    if (b >= 1e9) return (b / 1e9).toFixed(1) + ' GB';
    if (b >= 1e6) return Math.round(b / 1e6) + ' MB';
    return b + ' bytes';
  }

  function driveLabel(d) {
    return d.model + ', ' + sizeText(d.size) + ' (' + d.path + ')';
  }

  // the app unmounts the drive before it writes: said before the button, so open files can be closed first
  function unmountNote(d) {
    const m = (d.mounted || []).map(x => x[1]);
    return m.length ? ' It is mounted at ' + m.join(', ') + ': the app unmounts it first, so close any files open on it.' : '';
  }

  // what the page offers for the picked drive
  function offer(d) {
    const p = d.plan || {};
    if (p.action === 'write') return { action: 'write', button: 'Write the stick', say: 'Fits the radio: ' + p.layout + '. The page writes FW-NEW.bin to it and reads it back. Other files on the stick stay.' + unmountNote(d) };
    if (p.action === 'format') return { action: 'format', button: 'Format and write the stick', say: 'Doesn\'t fit the radio yet: ' + p.layout + '. ' + p.why + ' Formatting it (FAT32, or FAT16 on a small stick) fixes that and erases everything on it.' + unmountNote(d) };
    return { action: 'never', button: null, say: 'Can\'t be used: ' + (p.layout || 'unknown layout') + '. ' + (p.why || '') };
  }

  // what is on the drive: each partition (or the whole-drive file system) with its label and used space (lsblk knows
  // the used space only while it is mounted)
  function holds(d) {
    const one = (name, fstype, label, used) => name + ': ' + (fstype || 'no file system') + (label ? ' labelled "' + label + '"' : '') +
      ', ' + (used == null ? 'used space not known (not mounted)' : sizeText(used) + ' used');
    const parts = d.parts || [];
    if (parts.length) return parts.map(p => one(p.name, p.fstype, p.label, p.used)).join('; ');
    if (d.fstype) return one(d.name, d.fstype, d.label, d.used);
    return 'no partitions and no file system';
  }

  // the confirmation a format needs: it names the device, its size and what is on it, so the wrong one is easy to spot
  function confirmText(d) {
    return 'Erase everything on ' + d.path + ' (' + d.model + ', ' + sizeText(d.size) + ')? It holds ' + holds(d) +
      '. The format deletes all of it, and that can\'t be undone.';
  }
  function yesText(d) {
    return 'Erase ' + d.path + ' and write';
  }

  // what the app's answer means for the page
  function listSay(drives) {
    if (!drives.length) return 'No USB stick found. Plug one in, then look again.';
    return drives.length === 1 ? 'One USB drive found.' : drives.length + ' USB drives found.';
  }

  // docs/install.md's steps on the radio, short
  const NEXT_STEPS = [
    'Charge the radio\'s battery: a power cut part way leaves no working firmware.',
    'Turn the radio off and put the stick in its USB-A port.',
    'Turn the radio on. If it starts its firmware instead of the updater, turn it off and on again holding the update key (docs/install.md).',
    'Wait for "Finished." and "Remove USB drive to reboot.", then pull the stick out: the radio restarts into the new firmware.',
    'Keep the stick out afterwards: with it in at power-on, the radio installs the file again.',
  ];

  // what stick_make gets: a format only with the token the app gave for this drive's confirm step (stick_confirm)
  function makeArgs(d, img, format, token) {
    if (format && !token) throw new Error('a format needs the token of its confirm step');
    return { key: d.key, image: Array.from(img), format: !!format, token: format ? token : null };
  }

  const api = { sizeText, driveLabel, offer, holds, confirmText, yesText, listSay, makeArgs, NEXT_STEPS };
  root.PmrStick = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
