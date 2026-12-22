'use strict';
// web/stick.js: what the page says and offers for each drive the app lists (app/src/stick.rs decides the plan).
const test = require('node:test');
const assert = require('node:assert/strict');
const S = require('../stick.js');

const stick = (action, layout, why) => ({ path: '/dev/sdb', name: 'sdb', size: 8004304896, model: 'Generic Flash Disk', plan: { action, layout, why: why || '' } });

test('sizes read as on the box', () => {
  assert.equal(S.sizeText(8004304896), '8.0 GB');
  assert.equal(S.sizeText(1006632960), '1.0 GB');
  assert.equal(S.sizeText(512000000), '512 MB');
  assert.equal(S.sizeText(0), '0 bytes');
});

test('a fitting stick is written without a format', () => {
  const o = S.offer(stick('write', 'FAT32 on partition 1'));
  assert.equal(o.action, 'write');
  assert.equal(o.button, 'Write the stick');
  assert.match(o.say, /FAT32 on partition 1/);
});

test('a wrong layout is offered a format, and the confirmation names the drive', () => {
  const d = stick('format', 'exfat on partition 1', 'The radio reads only FAT32 or FAT16.');
  const o = S.offer(d);
  assert.equal(o.action, 'format');
  assert.match(o.say, /erases everything/);
  const c = S.confirmText(d);
  assert.match(c, /Generic Flash Disk/);
  assert.match(c, /8\.0 GB/);
  assert.match(c, /\/dev\/sdb/);
});

test('a drive no format can fix gets no button', () => {
  const o = S.offer(stick('never', '4096-byte sectors', 'Use another stick.'));
  assert.equal(o.button, null);
  assert.match(o.say, /4096-byte sectors/);
  assert.equal(S.offer({ model: 'x', size: 1, path: '/dev/sdz' }).button, null);   // no plan: nothing offered
});

test('the list and the next steps', () => {
  assert.match(S.listSay([]), /No USB stick found/);
  assert.equal(S.listSay([stick('write', 'FAT32')]), 'One USB drive found.');
  assert.ok(S.NEXT_STEPS.some(s => /USB-A port/.test(s)));
  assert.ok(S.NEXT_STEPS.some(s => /Remove USB drive to reboot/.test(s)));
});

test('the format confirmation names the device, labels, partitions and used space', () => {
  const d = Object.assign(stick('format', 'exfat on partition 1'), { parts: [{ name: 'sdb1', fstype: 'exfat', label: 'PHOTOS', used: 2147483648 }, { name: 'sdb2', fstype: 'ntfs', label: '', used: null }] });
  const c = S.confirmText(d);
  assert.match(c, /\/dev\/sdb/);
  assert.match(c, /sdb1: exfat labelled "PHOTOS", 2\.1 GB used/);
  assert.match(c, /sdb2: ntfs, used space not known/);
  assert.match(S.confirmText(stick('format', 'no file system')), /no partitions and no file system/);
  assert.equal(S.yesText(d), 'Erase /dev/sdb and write');
});

test('a format goes to the app only with its confirm step\'s token', () => {
  const d = Object.assign(stick('format', 'exfat on partition 1'), { key: 'K' });
  assert.throws(() => S.makeArgs(d, new Uint8Array([1, 2]), true, null));
  assert.deepEqual(S.makeArgs(d, new Uint8Array([1, 2]), true, 'T'), { key: 'K', image: [1, 2], format: true, token: 'T' });
  assert.deepEqual(S.makeArgs(d, new Uint8Array([1]), false, 'T'), { key: 'K', image: [1], format: false, token: null });
});

test('a mounted stick is said to be unmounted before the write', () => {
  const d = Object.assign(stick('write', 'FAT32 on partition 1'), { mounted: [['sdb1', '/mnt/stick']] });
  assert.match(S.offer(d).say, /mounted at \/mnt\/stick: the app unmounts it first/);
  assert.doesNotMatch(S.offer(stick('write', 'FAT32 on partition 1')).say, /unmounts/);
});
