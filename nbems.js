/* NBEMS forms in flmsg's file format, wrapped for the air as flwrap and fldigi do: build a form's text, wrap it with
 * its 16-bit checksum, find wrapped blocks in a decoder's text stream and check them, and the time a text takes on
 * the air. Written fresh for this project from the format's description; no fldigi, flwrap or flmsg code is used.
 *
 * The envelope: [WRAP:beg][WRAP:lf][WRAP:fn NAME]TEXT[WRAP:chksum XXXX][WRAP:end], where [WRAP:lf] says the text's
 * lines end in LF alone, and XXXX is the CRC-16 (reflected polynomial 0xA001, start 0xFFFF, no final XOR; the one
 * catalogued as CRC-16/MODBUS) of everything from [WRAP:beg] up to [WRAP:chksum, as four upper-case hex digits.
 * A form file: a <flmsg>VERSION line, the :hdr_fm: and :hdr_ed: headers (call and time of the first and last edit),
 * the form's tag line such as <ics213>, then one :tag:LENGTH value per field, LENGTH the value's character count
 * (a value may span lines). W1HKJ's help pages (w1hkj.org/flmsg-help, w1hkj.org/flwrap-help) describe the wrap and
 * its 16-bit checksum but not the bytes: the layout here is to be checked against flmsg on a laptop. */
(function (root) {
  'use strict';
  const BEG = '[WRAP:beg]', LF = '[WRAP:lf]', CRLF = '[WRAP:crlf]', FN = '[WRAP:fn ', SUM = '[WRAP:chksum ', END = '[WRAP:end]';
  const FLMSG_VERSION = '4.0.20';   // the version line flmsg reads the field layout by
  const KEEP = 20000;               // characters a stream holds while a block comes in; longer is cut short

  function crc16(s) {
    let c = 0xFFFF;
    for (let i = 0; i < s.length; i++) {
      c ^= s.charCodeAt(i) & 0xFF;
      for (let b = 0; b < 8; b++) c = c & 1 ? (c >>> 1) ^ 0xA001 : c >>> 1;
    }
    return c.toString(16).toUpperCase().padStart(4, '0');
  }

  // Printable ASCII and LF only: the air modes that carry these take 7-bit text, and the checksum is over bytes.
  const clean = v => String(v == null ? '' : v).replace(/\r\n?/g, '\n').replace(/[^\n\x20-\x7e]/g, '?');

  // The three forms to start with. Field tags as flmsg names them, to be checked against flmsg's own files.
  const FORMS = {
    ics213: { title: 'ICS-213 general message', ext: '213', fields: [
      ['inc', 'Incident'], ['to', 'To (name)'], ['p1', 'To (position)'], ['fm', 'From (name)'], ['p2', 'From (position)'],
      ['subj', 'Subject'], ['d1', 'Date'], ['t1', 'Time'], ['msg', 'Message', 1], ['s1', 'Approved by'], ['p3', 'Position'],
      ['reply', 'Reply', 1], ['d2', 'Reply date'], ['t2', 'Reply time'], ['s2', 'Replied by'], ['p4', 'Position']] },
    radiogram: { title: 'Radiogram (ARRL NTS)', ext: 'm2s', fields: [
      ['nbr', 'Number'], ['prec', 'Precedence'], ['hx', 'HX'], ['sta', 'Station of origin'], ['ck', 'Check'],
      ['org', 'Place of origin'], ['t1', 'Time filed'], ['d1', 'Date'], ['to', 'To', 1], ['tel', 'Telephone'],
      ['msg', 'Text', 1], ['sig', 'Signature'], ['opn', 'Operator note']] },
    plaintext: { title: 'Plain text', ext: 'p2s', fields: [
      ['tt', 'Title'], ['to', 'To'], ['fm', 'From'], ['dt', 'Date'], ['tm', 'Time'], ['sb', 'Subject'], ['mg', 'Message', 1]] },
  };

  // A radiogram's check: the words in its text (ARRL's count, groups split on spaces)
  const check = text => String(text || '').trim().split(/\s+/).filter(Boolean).length;
  const stamp = d => d.toISOString().replace(/[-:T]/g, '').slice(0, 14);
  const field = (tag, v) => ':' + tag + ':' + v.length + ' ' + v + '\n';

  // A form's file text from its field values; empty fields are left out (shorter on the air).
  function buildForm(id, values, opt) {
    const f = FORMS[id];
    if (!f) throw new Error('unknown form ' + id);
    opt = opt || {};
    const hdr = '\n' + clean(opt.call || 'NOCALL').toUpperCase() + ' ' + stamp(opt.when || new Date());
    let t = '<flmsg>' + FLMSG_VERSION + '\n' + field('hdr_fm', hdr) + field('hdr_ed', hdr) + '<' + id + '>\n';
    for (const [tag] of f.fields) {
      let v = clean(values && values[tag]).replace(/\s+$/, '');
      if (id === 'radiogram' && tag === 'ck' && !v && values && values.msg) v = String(check(values.msg));
      if (v) t += field(tag, v);
    }
    return t;
  }
  const fileName = (id, opt) => {
    const f = FORMS[id], base = String((opt && opt.name) || id).replace(/[^A-Za-z0-9_-]/g, '').slice(0, 40) || id;
    return base + '.' + f.ext;
  };

  function wrap(name, text) {
    const head = BEG + LF + FN + String(name).replace(/[\]\r\n]/g, '') + ']' + clean(text);
    return head + SUM + crc16(head) + ']' + END;
  }

  // One block, from [WRAP:beg] to [WRAP:end] or as far as it came. state: 'good', 'bad' (the checksum differs)
  // or 'short' (no end mark or no checksum). CR LF as some decoders give it is tried as LF too.
  function unwrap(block) {
    const b = block.indexOf(BEG), r = { state: 'short', name: '', text: '', sum: '', want: '' };
    if (b < 0) return r;
    const s = block.indexOf(SUM, b), e = block.indexOf(END, b);
    const body = block.slice(b, s >= 0 ? s : e >= 0 ? e : block.length);
    const n = body.indexOf(FN), close = n >= 0 ? body.indexOf(']', n) : -1;
    r.name = close > 0 ? body.slice(n + FN.length, close) : '';
    r.text = (close > 0 ? body.slice(close + 1) : body.slice(BEG.length).replace(LF, '').replace(CRLF, '')).replace(/\r\n/g, '\n');
    if (s < 0 || e < 0 || e < s) return r;
    r.want = block.slice(s + SUM.length, block.indexOf(']', s)).trim().toUpperCase();
    r.sum = crc16(body);
    if (r.sum !== r.want) { const lf = crc16(body.replace(/\r\n/g, '\n')); if (lf === r.want) r.sum = lf; }
    r.state = r.sum === r.want ? 'good' : 'bad';
    return r;
  }

  // A form file's fields: { version, form, title, from, edited, fields: [[tag, label, value]] }; tags this page doesn't
  // know are kept under their own name.
  function parseForm(text) {
    const r = { version: '', form: '', title: '', from: '', edited: '', fields: [] };
    let i = 0;
    const m = /^<flmsg>([^\n]*)\n/.exec(text);
    if (m) { r.version = m[1]; i = m[0].length; }
    while (i < text.length) {
      if (text[i] === '<') {
        const c = text.indexOf('>', i);
        if (c < 0) break;
        r.form = text.slice(i + 1, c); i = c + 1; if (text[i] === '\n') i++; continue;
      }
      const f = /^:([A-Za-z0-9_]+):(\d+) /.exec(text.slice(i, i + 40));
      if (!f) { const nl = text.indexOf('\n', i); if (nl < 0) break; i = nl + 1; continue; }
      i += f[0].length;
      let v = text.slice(i, i + Number(f[2]));
      i += v.length; if (text[i] === '\n') i++;
      v = v.replace(/^\n/, '');
      if (f[1] === 'hdr_fm') r.from = v; else if (f[1] === 'hdr_ed') r.edited = v;
      else {
        const known = FORMS[r.form] && FORMS[r.form].fields.find(x => x[0] === f[1]);
        r.fields.push([f[1], known ? known[1] : f[1], v]);
      }
    }
    r.title = FORMS[r.form] ? FORMS[r.form].title : r.form || 'Unknown form';
    return r;
  }

  // Wrapped blocks in each decoder's text stream, as it comes in pieces. push() returns the blocks it finished.
  class Scanner {
    constructor(keep) { this.keep = keep || KEEP; this.buf = {}; }
    push(source, text, newline) {
      let b = (this.buf[source] || '') + (text || '') + (newline ? '\n' : '');
      const out = [];
      for (;;) {
        const s = b.indexOf(BEG);
        if (s < 0) { b = b.slice(-(BEG.length - 1)); break; }   // keep a tail that may start a mark
        b = b.slice(s);
        const again = b.indexOf(BEG, BEG.length), e = b.indexOf(END);
        if (again >= 0 && (e < 0 || again < e)) { out.push(this.found(source, b.slice(0, again))); b = b.slice(again); continue; }
        if (e < 0) {
          if (b.length > this.keep) { out.push(this.found(source, b)); b = ''; }
          break;
        }
        out.push(this.found(source, b.slice(0, e + END.length)));
        b = b.slice(e + END.length);
      }
      this.buf[source] = b;
      return out;
    }
    found(source, block) { const r = unwrap(block); r.source = source; r.form = r.state === 'short' && !r.text ? null : parseForm(r.text); return r; }
    // the block coming in on a source ('' when none)
    partial(source) { const b = this.buf[source] || ''; return b.startsWith(BEG) ? b : ''; }
    // the stream ended (the operator closed it, the link dropped): a block still open is cut short
    flush(source) { const b = this.partial(source); this.buf[source] = ''; return b ? [this.found(source, b)] : []; }
    clear() { this.buf = {}; }
  }

  // Bits per character in PSK's varicode, character codes 0 to 127, plus the two-zero gap after each.
  const VARI = 'aaaaaaaaa85aa5aaaaaaaaaaaaaaaaaa19999aa988997679888899999989979aa7888788979988888987799999a999a9a47662676498564369553677879a9aaa';
  const PSK_BAUD = { psk31: 31.25, psk63: 62.5, psk125: 125 };
  // Seconds on the air for text in a mode: psk31, psk63, psk125 (the radio's PSK speeds; LF goes as CR LF) or
  // olivia-TONES-BANDWIDTH (64 symbols per block carry log2(TONES) characters). null for a mode that can't carry it.
  function airtime(text, mode) {
    if (PSK_BAUD[mode]) {
      let bits = 0;
      for (const ch of String(text).replace(/\n/g, '\r\n')) bits += parseInt(VARI[ch.charCodeAt(0) & 0x7f], 16) + 2;
      return bits / PSK_BAUD[mode];
    }
    const o = /^olivia-(\d+)-(\d+)$/.exec(mode);
    if (o) { const tones = Number(o[1]), baud = Number(o[2]) / tones, per = Math.log2(tones); return Math.ceil(String(text).length / per) * 64 / baud; }
    return null;
  }
  // Why a mode can't carry a wrapped form ('' when it can): RTTY's ITA2 has no lower case, [ ] < > or _.
  function carries(mode) {
    if (mode === 2) return 'RTTY can\'t carry a form: its character set has no lower case, [ ] < > or _. Put the radio in PSK.';
    if (mode === 3) return '';
    return 'Put the radio in PSK to send a form.';
  }

  // Sends a long text through the radio's TEXT_SEND queue a piece at a time, each piece no longer than the room the
  // radio's last TEXT_STATE gave. Nothing goes until start(), which the page calls only on the operator's Send.
  // send(target, text, flags) resolves to the radio's TEXT_STATE answer, or rejects with its error.
  class Feeder {
    constructor(send, now) { this.send = send; this.now = now || (() => Date.now()); this.reset(); }
    reset() { this.run = (this.run || 0) + 1; this.target = 0; this.rest = ''; this.room = 0; this.busy = false; this.sent = 0; this.total = 0; this.error = null; this.done = false; this.left = 0; this.over = false; this.cut = false; this.held = 0; this.heldAt = this.now(); }
    get active() { return !!this.target && !this.done; }
    // left: what the radio still holds of it by its TEXT_STATE, up to 126 characters after the last piece is given
    get sending() { return this.active || this.left > 0; }
    start(target, text, room) {
      if (this.active) return false;
      this.reset();
      this.target = target; this.rest = text; this.total = text.length; this.room = room > 0 ? room : 126;
      return this.pump();
    }
    // a TEXT_STATE pushed by the radio: false when it isn't this send's, else a promise that settles when the pieces it
    // let in are given
    state(f) {
      if (f && this.target && f.target === this.target && !this.over && (this.error === null || this.left > 0)) { this.left = f.queued; this.over = this.done && !f.queued; }
      if (!this.active || !f || f.target !== this.target) return false;
      this.room = f.room;
      if (!this.busy) { this.held = f.queued; this.heldAt = this.now(); }
      // the radio puts its end mark (room 0) when the text runs dry; empty with room, after a piece went in, is text dropped by a stop
      if (f.queued === 0 && this.rest && !this.busy && (f.room === 0 || this.sent > 0)) { this.fail('ended'); return Promise.resolve(false); }
      if (f.queued === 0 && f.room > 0 && this.busy && this.sent > 0) this.cut = true;   // the piece on its way would start the sending again
      return this.pump();
    }
    // What the radio holds, against the clock: PSK125, the fastest, has a character of no less than 3 bits. Text gone sooner
    // was dropped by a stop, though the piece that came just behind it shows as queued.
    gone(held, piece) {
      const t = this.now(), cut = this.sent > 0 && this.held + piece - held > 45 * ((t - this.heldAt) / 1000 + 1);
      this.held = held; this.heldAt = t;
      return cut;
    }
    // a piece's answer that comes after its form was stopped and another started (run) is the old form's: ignored
    async pump() {
      const run = this.run;
      while (this.active && this.rest && !this.busy && this.room > 0) {
        const piece = this.rest.slice(0, this.room);
        this.busy = true;
        try {
          const a = await this.send(this.target, piece, 1);
          if (run !== this.run) return false;
          if (a && typeof a.queued === 'number' && this.gone(a.queued, piece.length)) this.cut = true;
          this.rest = this.rest.slice(piece.length); this.sent += piece.length;
          this.room = a && typeof a.room === 'number' ? a.room : 0;
          if (this.cut) { this.busy = false; this.fail('ended'); return false; }
        } catch (e) {
          if (run !== this.run) return false;
          this.busy = false;
          if (this.error === null) this.fail(e && e.takenBack ? 'stopped' : e && e.code !== undefined ? e.code : 'error');
          return false;
        }
        this.busy = false;
      }
      if (this.active && !this.rest) this.done = true;
      return !this.error;
    }
    fail(why) { this.error = why; this.rest = ''; this.done = true; }
    stop() { const was = this.sending; this.fail('stopped'); return was; }
  }

  const api = { BEG, END, FLMSG_VERSION, FORMS, crc16, clean, check, buildForm, fileName, wrap, unwrap, parseForm, Scanner, airtime, carries, Feeder };
  root.OprotoNbems = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
