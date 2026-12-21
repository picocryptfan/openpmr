/* Key entry for sealed voice and data (docs/hop-crypt-design.md §2), for the
 * web app: the passphrase and net name to the master by WebCrypto's PBKDF2
 * (SHA-512, 200 000 iterations, salt "pmr171-hc1/" + net name), the key id
 * by its HKDF (SHA-512, empty salt, info "id", first 2 bytes), and KEY_SET's
 * payload (docs/protocol.md, 0xA1). No library. The passphrase and master
 * are never stored. A classic script: in a page it sets window.Keys, in Node
 * it is a module. Tested on firmware/test/vectors/crypt.json. */
(function (root) {
  'use strict';
  const SALT_PREFIX = 'pmr171-hc1/', ITERATIONS = 200000, NET_MAX = 12, SLOTS = 4;
  const LABELS = ['voice', 'data', 'link', 'hop', 'rendezvous', 'id'];
  const T = { KEY_LIST: 0xA0, KEY_SET: 0xA1, KEY_CLEAR: 0xA2 }, KEY_ALL = 0xFF, CAP_CRYPT = 1 << 19;
  const subtle = () => globalThis.crypto.subtle;
  const bytes = v => (typeof v === 'string' ? new TextEncoder().encode(v) : v);

  function checkNet(n) {
    if (n.length > NET_MAX) throw new Error('net name over 12 characters');
    for (const b of n) if (b < 0x20 || b > 0x7E) throw new Error('net name: letters, digits, spaces and punctuation only');
  }

  async function deriveMaster(pass, net, iterations = ITERATIONS) {
    const p = bytes(pass), n = bytes(net || '');
    if (!p.length) throw new Error('empty passphrase');
    checkNet(n);
    const salt = new Uint8Array(SALT_PREFIX.length + n.length);
    salt.set(bytes(SALT_PREFIX));
    salt.set(n, SALT_PREFIX.length);
    const k = await subtle().importKey('raw', p, 'PBKDF2', false, ['deriveBits']);
    return new Uint8Array(await subtle().deriveBits({ name: 'PBKDF2', hash: 'SHA-512', salt, iterations }, k, 256));
  }

  async function subkey(master, label) {
    if (!LABELS.includes(label)) throw new Error('unknown sub-key ' + label);
    const k = await subtle().importKey('raw', master, 'HKDF', false, ['deriveBits']);
    return new Uint8Array(await subtle().deriveBits(
      { name: 'HKDF', hash: 'SHA-512', salt: new Uint8Array(0), info: bytes(label) }, k, 256));
  }

  async function keyId(master) {
    const s = await subkey(master, 'id');
    return (s[0] << 8) | s[1];
  }
  const idText = id => id.toString(16).toUpperCase().padStart(4, '0');

  /* KEY_SET: u8 slot, u8 net name length, the net name, the 32-byte master */
  function keySetPayload(slot, net, master) {
    const n = bytes(net || '');
    if (!(slot >= 0 && slot < SLOTS)) throw new Error('slot 0-3');
    checkNet(n);
    if (master.length !== 32) throw new Error('master of 32 bytes');
    const p = new Uint8Array(2 + n.length + 32);
    p[0] = slot; p[1] = n.length; p.set(n, 2); p.set(master, 2 + n.length);
    return p;
  }

  /* KEY_LIST from the radio: [{slot, present, id, net}], or null when it doesn't parse */
  function keyListParse(p) {
    if (!p.length) return null;
    const out = [];
    let at = 1;
    if (p[0] > SLOTS) return null;
    for (let i = 0; i < p[0]; i++) {
      if (p.length - at < 4) return null;
      const len = p[at + 3];
      if (len > NET_MAX || p.length - at - 4 < len) return null;
      out.push({ slot: i, present: p[at] === 1, id: p[at + 1] | (p[at + 2] << 8),
        net: new TextDecoder().decode(p.subarray(at + 4, at + 4 + len)) });
      at += 4 + len;
    }
    return at === p.length ? out : null;
  }

  const api = { SALT_PREFIX, ITERATIONS, NET_MAX, SLOTS, LABELS, T, KEY_ALL, CAP_CRYPT,
    deriveMaster, subkey, keyId, idText, keySetPayload, keyListParse };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.Keys = api;
})(typeof window !== 'undefined' ? window : this);
