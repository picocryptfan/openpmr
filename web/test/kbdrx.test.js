'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const O = require('../oproto.js');
const D = require('../decoders.js');

const viaCodec = f => { const d = O.decodePayload(O.T.TEXT, O.encodePayload(O.T.TEXT, f)); return d.fields || d; };

test('kbd-rx: TEXT from the CW, RTTY and PSK decoders through the codec, kept by source', () => {
  const log = new D.TextLog();
  assert.deepEqual(D.TEXT_SOURCE, { 1: 'CW', 2: 'RTTY', 3: 'PSK' }, 'the same values as TEXT_SEND targets');
  assert.equal(log.add(viaCodec({ source: 2, flags: 1, text: 'RYRY' })), 2);
  assert.equal(log.add(viaCodec({ source: 2, flags: 0, text: 'DE VE1' })), 2);
  assert.equal(log.add(viaCodec({ source: 3, flags: 0, text: 'cq cq' })), 3);
  assert.equal(log.add(viaCodec({ source: 1, flags: 1, text: 'TEST' })), 1);
  assert.equal(log.add(viaCodec({ source: 2, flags: 1, text: '' })), 2, 'an empty TEXT with the flag ends the line');
  assert.equal(log.text[2], 'RYRY\nDE VE1\n');
  assert.equal(log.text[3], 'cq cq');
  assert.equal(log.text[1], 'TEST\n');
  assert.equal(log.add(viaCodec({ source: 4, flags: 0, text: 'FT8' })), 0, 'FT8 text is not this log\'s');
  log.clear();
  assert.equal(log.text[2], '');
});

test('kbd-rx: each source keeps its last characters', () => {
  const log = new D.TextLog(8);
  log.add({ source: 3, flags: 0, text: '0123456789' });
  assert.equal(log.text[3], '23456789');
});

test('kbd-rx: the radio frame for TEXT, as firmware/test/test_kbdrx_glue.c batches it', () => {
  const bytes = O.encodePayload(O.T.TEXT, { source: 1, flags: 0, text: 'CQ D' });
  assert.deepEqual(Array.from(bytes), [1, 0, 0x43, 0x51, 0x20, 0x44]);
});
