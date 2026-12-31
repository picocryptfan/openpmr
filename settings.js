/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware web app: the Settings and Panel views' logic (docs/protocol.md §3, 1.1). The radio's own
 * menu read over the link, each value as the radio shows it, steps and sets, changes pushed from the radio,
 * search, settings in the backup file beside the channels, and the front panel's keys. No page code here. */
(function (root) {
  const O = root.Oproto || require('./oproto.js');
  const T = O.T;
  const texted = i => i.kind === 6;                                // a text row: its text goes in a backup, marked by its kind
  const valued = i => (i.kind >= 1 && i.kind <= 3) || texted(i);   // list, number, on/off, text: these go in a backup
  // A number row shows its stored value x its multiplier (settings.c's mul; Screen sleep is stored in 10 s, FM station
  // in 10 kHz). The link carries no multiplier, so it comes from the table the app ships (web/settings-table.js),
  // by the row's stable id; a row not in it (UHSDR's menu) shows its value as stored.
  let MULS = null;
  function mulOf(item) {
    if (!MULS) {
      const t = root.OprotoSettingsTable || (typeof require === 'function' ? require('./settings-table.js') : null);
      MULS = new Map(t ? t.rows.map(r => [r[0], r[8] || 1]) : []);
      REVS = new Set(t ? t.rows.filter(r => r[13]).map(r => r[0]) : []);
      ZEROS = new Map(t ? t.rows.filter(r => r[2] === 6).map(r => [r[0], r[10]]) : []);
      ZEROS_OFF = new Map(t ? t.rows.filter(r => r[2] === 2 && r[10]).map(r => [r[0], r[10]]) : []);   // a number row's word for 0
      LIVE = new Set(t && t.live ? t.live : []);
      STORED = new Set((t && t.stored) || []);
      HIOFF = new Set((t && t.hioff) || []); TENTHS = new Set((t && t.tenths) || []); GLUE = new Set((t && t.glue) || []);
      ROWS = new Map(t ? t.rows.map(r => [r[0], r]) : []);
    }
    return MULS.get(item) || 1;
  }
  // A row the radio shows as its top minus the stored value (settings.h ST_F_REV: Brightness, LED brightness, where 0
  // stored is the brightest), from the same table.
  let REVS = null, ZEROS = null, ZEROS_OFF = null;
  // A row the radio keeps but nothing acts on yet (settings.h ST_F_STORED: its page draws the value with " *")
  let STORED = null;
  function storedOnly(item) { mulOf(item); return STORED.has(item); }
  function revOf(item) { mulOf(item); return REVS.has(item); }
  // A text row's own text: with none the radio shows its zero word ("factory", "empty", "none"), which is no text.
  function rowText(i) { mulOf(i.item); const t = i.value.text || ''; return t && t === ZEROS.get(i.item) ? '' : t; }
  // fix-344-5: a row whose range moves with the mode or the board (the table's live rows, settings.c row_lo, row_hi)
  let LIVE = null;
  // Rows whose top shows the zero word too (RX codec gain), rows in 0.1 W, rows the radio words as it goes
  let HIOFF = null, TENTHS = null, GLUE = null, ROWS = null;
  function liveOf(item) { mulOf(item); return LIVE.has(item); }
  // A number row's value both ways (#77 round 3): to the value as shown (back false), or from a typed shown value to
  // the stored one (back true), rounded to the row's step from its low end and kept in its range, so a top value off
  // the step's grid (NR strength's 200, by 5 from 1) stays reachable (#77 round 4). NaN for a value that is not a number.
  function shownValue(i, x, back) {
    const mul = mulOf(i.item), n = Number(x), rev = revOf(i.item), hi = i.value ? i.value.max : 0;
    if (!back) return (rev ? hi - n : n) * mul;
    const step = (i.desc && i.desc.step) || 1, lo = i.value ? i.value.min : 0, v = rev ? hi - n / mul : n / mul;
    const r = lo + Math.round((v - lo) / step) * step;
    return i.value ? Math.min(hi, Math.max(lo, r)) : r;
  }

  const TX_TIMER = 0x4000 + 437, TX_TIMER_OFF = 61;   // settings.c: 40 to 60 s, 61 off, then 2, 3, 5 and 10 min; to test.14 a number row that ends at off
  const LOW_POWER = 0x4000 + 996, TUNE_POWER = 0x4000 + 313, POINT_STEP = 0x1000 + 56, POWER_WATTS = 0x4000 + 989, POWER_PCT = 0x4000 + 1014;
  // A number row's value as the radio shows it: the rows in 0.1 W in watts
  const numberOf = (i, v) => (mulOf(i.item), TENTHS.has(i.item) ? v / 10 : shownValue(i, v));
  // sec-fixes-3: a stored value in the radio's words, as its settings.c st_text writes them; null when this page can't
  // tell: a list with no choices or a value past them, an older radio's number that isn't shown as stored, or a row the
  // radio words by itself (its current value reads otherwise than here).
  function wordsOf(i, v) {
    const say = x => {
      if (i.kind === 1 || i.kind === 3) {
        const c = i.desc && i.desc.choices;
        if (c && c.length) return c[x - i.value.min] === undefined ? null : c[x - i.value.min];
        return i.kind === 3 ? (x ? 'on' : 'off') : null;
      }
      if (i.item === TX_TIMER && x === TX_TIMER_OFF) return 'off';   // a radio to test.14, where the timer is a number row
      const shown = numberOf(i, x), zero = ZEROS_OFF.get(i.item) || '';
      if (zero && (shown === 0 || (HIOFF.has(i.item) && x === i.value.max))) return zero;
      if (TENTHS.has(i.item)) return shown.toFixed(1) + ' W';
      if (i.desc) return shown + i.desc.unit;
      const now = String(i.value.text), n = String(shownValue(i, i.value.value));
      return now.startsWith(n) && !/^[\d.]/.test(now.slice(n.length)) ? shown + now.slice(n.length) : null;
    };
    const now = say(i.value.value);
    return now === null || now === i.value.text || i.kind !== 2 ? say(v) : null;
  }
  const low = x => String(x === undefined || x === null ? '' : x).trim().toLowerCase();
  const CW_TAIL = 0x4000 + 89;   // TX to RX delay
  // Rows whose stored values were numbered otherwise in a release, each numbering's words from 0 up (from its settings.c,
  // web/test/fixtures/settings-words.json): Linked view to test.10, Tuning step to test.10, Tune power in test.5 and 6,
  // then to test.12.
  const MOVED = new Map([[0x4000 + 550, [['when linked', 'never']]], [0x4000 + 4, [['1 hz', '10 hz', '100 hz', '1 khz', '10 khz', '100 khz', '1 mhz']]],
    [TUNE_POWER, [['full', '5 w', '2 w', '1 w', '0.5 w', 'as tx power'], [...Array.from({ length: 25 }, (_, n) => String(25 - n)), 'as tx power']]]]);
  // The words of a list's value, past its live range too when the row counts as this page's table does
  function listWords(i, v) {
    const is = wordsOf(i, v), r = is === null && i.kind === 1 && i.value ? (mulOf(i.item), ROWS.get(i.item)) : null;
    return r && r[11] && i.value.max === r[6] && r[11][v - r[5]] !== undefined ? r[11][v - r[5]] : is;
  }
  // The radio words a value kept from another mode or board as the end of its live range (settings.c st_clamp): where the
  // top step is 25, Tune power's 0 to 4 read "25", and so do Point step's 26 to 30.
  function endWords(i, v, said) { return said === '25' && (i.item === TUNE_POWER ? v >= 0 && v < 5 : i.item === POINT_STEP && v > 25); }
  // A backup row from a version that numbered it otherwise: the words are that version's for the value, not this radio's.
  // Tune power's 0 as "25" is both that and endWords, so the file tells: newer, one with a row those versions lack.
  function movedSince(i, v, text, newer) {
    const said = low(text), was = MOVED.get(i.item), is = listWords(i, v), r = (mulOf(i.item), ROWS.get(i.item));   // mulOf fills ROWS
    if (!was || !said || (is !== null && said === low(is)) || (newer && endWords(i, v, said))) return false;
    return was.some(w => w[v] === said) || (!!r && low(r[11][v - r[5]]) === said);   // or an older radio, and this version's file
  }
  // A backup row's words name another value than the one beside them: another of the row's choices, another number, or
  // off against a value that is on. Words this page can't read are no disagreement: the list never repeats them. renamed: a
  // row of UHSDR's old menu, whose numbers are in units of its own, so only its on and off are read.
  function disagrees(i, v, text, renamed) {
    const said = low(text), is = listWords(i, v), zero = low(ZEROS_OFF.get(i.item) || 'off');
    if (!said || is === null || said === low(is) || endWords(i, v, said)) return false;
    const choices = i.kind === 2 ? [zero] : (i.desc && i.desc.choices && i.desc.choices.length ? i.desc.choices : ['off', 'on']).map(low);
    if (renamed) return (said === 'off' && choices.includes('off')) || (said === 'on' && low(is) === 'off');
    if (i.kind !== 2) return choices.includes(said) || said === 'off';
    if (GLUE.has(i.item) && !/^\d+$/.test(said)) return false;   // a satellite's name and pass, "set by computer"
    const n = parseFloat(said);
    if (i.item === CW_TAIL && n === v * 10) return false;   // test.16 and before said 10 ms a step: the setting is the same, the time was longer
    return Number.isNaN(n) ? said === 'off' || said === zero : n !== numberOf(i, v);
  }
  // What a restore's plan leaves out for its words, for the page: rows renumbered since, then an older version's watts, then rows that disagree.
  function leftOut(plan) {
    const names = l => l.map(c => String(c.label).split(' / ').pop()).join(', '), m = plan.moved, one = m.length === 1;
    return (m.length ? ' Left out: ' + names(m) + (one ? '. This setting has' : '. These settings have') + ' moved since this file was saved; set ' + (one ? 'it' : 'them') + ' by hand.' : '') +
      (plan.older.length ? ' Left out: ' + names(plan.older) + '. The file was saved by an older version; set it by hand.' : '') +
      (plan.refused.length ? ' Refused, as the file says one thing and holds another: ' + names(plan.refused) + '. Don\'t trust a file that does this.' : '');
  }
  // What a restore did, for the page. A Crypt row left out for want of its tick is named.
  function restored(r) {
    const n = r.skipped - r.crypt.length;
    return 'Set ' + r.done + (n ? '; left ' + n + (n === 1 ? ' TX setting as it was' : ' TX settings as they were') : '') +
      (r.crypt.length ? '; not ticked, so not changed: ' + r.crypt.join(', ') : '') +
      (r.held.length ? '; the radio holds another value: ' + r.held.map(x => x.label + ' ' + x.text).join(', ') : '') +
      (r.errors.length ? '; refused: ' + r.errors.map(x => x.label + ' (' + x.error + ')').join(', ') : '') + '.' +
      (r.lost ? ' The link to the radio was lost, so ' + r.lost + ' more may not be set. Once the page is connected again, press Read settings and restore the same file: it sets only what is still missing.' : '');
  }
  // Crypt going off, or its key slot changing (by the radio's label): the next transmission would go out in clear, or
  // under another key. Crypt coming on is neither.
  const CRYPT = new Map([['crypt', (v, now) => !v && !!now], ['key slot', (v, now) => v !== now], ['crypt key', (v, now) => v !== now]]);
  // The settings that let the radio transmit by itself or on another program's word, by the radio's label: whether a
  // change from now to v lets it do so, or do so more often. Most have no TX flag, so that turning them off is never
  // held up while transmitting (settings.c). JS8's automatic replies are not a setting: the JS8 view turns them on.
  const more = (v, now) => v > now, on = (v, now) => !!v && !now, sooner = (v, now) => !!v && (!now || v < now);
  // VOX hears only the computer's sound (pmr171_vox_glue.c pc_sound_sent), so TX audio from USB (3, 4) counts with VOX on;
  // so does mic (0) from line in (1, 2), since plain DIGI sends the computer's sound on mic too.
  const usb = (v, now, vox) => vox && (v >= 3 && now < 3 || v === 0 && (now === 1 || now === 2));
  const STARTS_TX = new Map([['tx audio from', usb], ['mic/line select', usb], ['vox', sooner], ['vox_en', sooner], ['vox level', sooner], ['vox_threshold', sooner],
    ['aprs beacon', sooner], ['kiss tnc', on], ['cw beacon', on], ['beacon mode', on], ['a-call count', more],
    ['ptt by usb rts', on], ['ptt via virtual rts', on], ['rs-232 cat', on], ['usb control', on],
    ['cw practice', (v, now) => !v && !!now]]);   // on, it refuses every transmission
  // The settings table (docs/settings-app.md §3, capability bit 29): MENU_READ starts with its groups, 0xD000 + the
  // group's number, and their rows, each id 0x4000 + its store id (stable across builds); an older radio's UHSDR tree
  // follows under a group labelled "UHSDR menu" in the same range (0xD00C then; this radio's A-CALL is 0xD00C and
  // Broadcast FM 0xD00D), so that group is found by its label and the table has no fixed count of groups (apps-fix-2).
  // SET_DESC gives a row's choices, step, unit and help.
  const SGROUP = 0xD000, UHSDR_LABEL = 'UHSDR menu';
  const sgroupId = id => id > SGROUP && id < SGROUP + 0x1000;   // 0xD000 + a group's number
  // A backup from before the table (version 1) names UHSDR's menu items, and these went with the table (6 Dec 2026):
  // the old label's last part, the row's store id, and the old value turned into the row's (BACKLIGHT counted 5 as
  // the brightest, the row's store value 0).
  const V1 = new Map([
    ['backlight', [497, v => 5 - v]], ['lcd auto blank', [177]], ['key beep volume', [309]],
    ['vswr-threshold', [426]], ['vswr protect.threshold', [426]], ['scan on a signal', [557]], ['scan wait after', [558]],
    ['scan time on signal', [559]], ['scan stop level', [491]], ['scan priority channel', [560]], ['clock source', [552]],
    ['key-led', [495]], ['led_brightness', [496, v => 5 - v]], ['dbm display', [359]], ['scope 1/speed', [81]],
    ['wfall 1/speed', [291]], ['wfall colours', [179]],
    ['key beep frequency', [308]], ['max volume', [10]], ['lineout gain', [372]], ['rx eq bass', [360]],
    ['rx eq treble', [361]], ['rx eq 500hz', [649]], ['rx eq 1khz', [650]], ['rx eq 2khz', [651]], ['bt volume', [492]],
    ['bt mic level', [493]], ['bt music volume', [494]],
    ['tot-timer', [437]], ['tune power level', [313]], ['mic/line select', [5]], ['mic input gain', [78]],
    ['line input gain', [79]], ['tx compressor', [655]], ['tx eq bass', [364]], ['tx eq treble', [365]],
    ['tx eq 500hz', [652]], ['tx eq 1khz', [653]], ['tx eq 2khz', [654]], ['vox_en', [506]], ['vox_threshold', [507]],
    ['agc wdsp mode', [375]], ['agc wdsp threshold', [376]], ['rx nb setting', [76]], ['dsp nb time', [565]], ['dsp nr strength', [161]], ['dsp nr type', [563]], ['dsp lms gain', [564]], ['dsp notch width', [648]], ['dsp nb', [0x1000 + 65]], ['dsp notch freq', [356]],
    ['rx edge low', [656]], ['rx edge high', [657]], ['cw edge low', [658]], ['cw edge high', [659]], ['band-pull', [505]],
    ['cw keyer speed', [13]], ['cw keyer mode', [14]], ['cw keyer weight', [388]], ['cw side/offset freq', [80]],
    ['cw sidetone gain', [15]], ['cw paddle reverse', [88]], ['cw tx->rx delay', [89]],
    ['cw decoder enable', [404]], ['fm squelch', [304]], ['fm deviation', [0x1004]], ['fm sub tone gen', [302]],
    ['fm sub tone det', [307]], ['fm tone burst', [303]],
    ['signal threshold', [410]], ['ft8', [523]], ['ft8 tx wd', [524]], ['olivia pair', [667]], ['olivia centre', [668]],   // settings-move-7
    ['decoder', [540]], ['wefax lpm', [660]], ['wefax ioc', [661]],
    ['gps', [541]], ['gps clock', [542]], ['gps grid', [543]], ['aprs beacon', [544]], ['aprs ssid', [545]],   // settings-g7-10
    ['aprs path', [546]], ['aprs symbol', [547]], ['kiss tnc', [548]],
    ['crypt', [619]], ['crypt key', [620]], ['crypt receive', [621]], ['own id', [622]], ['target id', [623]], ['hop', [624]], ['hop set', [625]],
    ['hop start', [626, v => Math.round(v / 1000)]], ['hop end', [628, v => Math.round(v / 1000)]], ['hop step', [630]],   // Hz to the row's kHz
    ['hop mem first', [631]], ['hop mem last', [632]], ['hop rate', [633]], ['hop pattern', [634]], ['hop time', [635]], ['hop hold', [636]],
    ['usb/sdr', [436]], ['rs-232 cat', [438]], ['ptt via virtual rts', [409]],   // settings-g89
    ['fan-en-temp', [498]], ['fan-auto', [499]], ['tuner', [566]], ['tuner auto', [567]], ['vswr-tuner', [568]],
    ['tuner time', [569]], ['tuner steps', [570]], ['low voltage shutdown', [0x1008]], ['low voltage threshold', [387, v => v + 30]],
    ['save out-of-band freq.', [0x1003]], ['rx filter model', [434, v => (v > 7 ? 8 : v)]],
  ]);
  const DSP_MODE = 0x1000 + 66, FM_ROWS = [4, 17];   // settings.c ST_R_DSP_MODE; the Mode row's FM and APRS
  const RF_GAIN = 0x1000 + 59, PREAMP = 0x1000 + 62;   // settings.c ST_R_RF_GAIN, ST_R_PREAMP
  // Channel levels, and the rows a channel's own levels stand in for while it is in use (pmr171_chanui_glue.c lv_get):
  // volume, handset volume, FM squelch, RF gain, preamp, AGC and its threshold, RX bass and treble, mic gain. The app can't
  // tell whether a channel is in use, so with the setting on a settings copy is taken and put back with it off for the while.
  const CLOCK_ROWS = new Set([0x1000 + 27, 0x1000 + 28, 0x1000 + 29]);   // the clock's hour, minute and second: a restore never sets the clock back to the file's
  // The page's line about a row changed on the radio itself. None for the clock: the radio pushes its second every second, and it wiped "Saved a backup" away
  const pushedWords = (path, f) => (f.flags & O.SF.PUSHED && !CLOCK_ROWS.has(f.item) ? path + ' changed on the radio: ' + f.text + '.' : '');
  const CHAN_LEVELS = 0x4000 + 510;
  const LEVELS = new Set([0x1000 + 58, 0x4000 + 488, 0x4000 + 304, RF_GAIN, PREAMP, 0x4000 + 375, 0x4000 + 376, 0x4000 + 360, 0x4000 + 361, 0x4000 + 78]);
  // fix-344-4: what a row's live range follows on the radio (settings.c row_lo, row_hi): the mode (Tune power's lowest
  // is 5 in FM, 0 outside it on a top-30 board) and the board's step tops, as STATE gives them
  const boundKey = s => (s ? [s.mode, s.step_top, s.step_fm_top].join('/') : '');
  // freedv-out: a list choice whose number is kept but which the radio no longer has (FreeDV in "Mode"): never offered
  const NO_CHOICE = '-';
  // SET_DESC_R's rest: from choice 0 the unit and the help, then choice names, each a length byte and its text.
  function descParse(f) {
    const b = f.raw instanceof Uint8Array ? f.raw : new Uint8Array(f.raw || []), dec = new TextDecoder();
    let i = 0;
    const str = () => { const n = b[i]; const t = dec.decode(b.subarray(i + 1, i + 1 + n)); i += 1 + n; return t; };
    const unit = f.from === 0 ? str() : '', help = f.from === 0 ? str() : '', names = [];
    while (i < b.length) names.push(str());
    return { item: f.item, from: f.from, count: f.count, step: f.step, unit, help, names };
  }
  class Settings {
    constructor() { this.items = []; this.byId = new Map(); this.offs = new Map(); }
    // The id of the "UHSDR menu" group, 0 when the radio sends none (kept for the items list it was found in)
    uhsdr() {
      if (this.uhsdrOf !== this.items) {
        const u = this.items.find(i => i.kind === 0 && i.parent === 0 && sgroupId(i.item) && i.label === UHSDR_LABEL);
        this.uhsdrOf = this.items; this.uhsdrId = u ? u.item : 0;
      }
      return this.uhsdrId;
    }
    inTable(i) { return sgroupId(i.parent) && i.parent !== this.uhsdr(); }
    tableGroup(i) { return i.kind === 0 && sgroupId(i.item) && i.item !== this.uhsdr(); }
    // The radio's Settings groups and their rows, as its own table lists them: [{ title, item, rows: [{ label, item,
    // note, help }] }]. None from a radio without the table: its whole menu is all there is.
    pages() {
      return this.items.filter(g => this.tableGroup(g)).map(g => ({ title: g.label, item: g, rows: this.items.filter(i => i.parent === g.item && i.kind !== 0)
        .map(i => ({ label: i.label, item: i, note: '', help: i.desc ? i.desc.help : '' })) }));
    }
    // A row's choices, step, unit and help, by SET_DESC from choice 0 on until all have come.
    async desc(session, i) {
      let from = 0, d = null;
      for (let n = 0; n < 256; n++) {
        const p = descParse(await session.request(T.SET_DESC, { item: i.item, from }, [T.SET_DESC_R]));
        if (!d) d = { count: p.count, step: p.step, unit: p.unit, help: p.help, choices: [] };
        d.choices.push(...p.names);
        from += p.names.length;
        if (from >= p.count || !p.names.length) break;
      }
      i.desc = d;
      return d;
    }
    // Reads one item again, so a refused change shows what the radio holds.
    refresh(session, item) { return session.request(T.SET_GET, { item }, [T.SETTING]).then(s => this.apply(s)); }
    // The whole tree, then each item's value; onEach(item) after each value.
    async read(session, onEach) {
      const got = { items: await O.menuRead(session) };
      this.items = got.items.map(i => Object.assign(i, { on: !!(i.flags & O.MF.ON), tx: !!(i.flags & O.MF.TX),
        restart: !!(i.flags & O.MF.RESTART), value: null }));
      this.byId = new Map(this.items.map(i => [i.item, i]));
      this.boundAt = boundKey(session.state);
      for (const i of this.items) {
        if (i.kind === 0) continue;
        this.apply(await session.request(T.SET_GET, { item: i.item }, [T.SETTING]));
        i.bound = i.value ? [i.value.min, i.value.max].join('/') : '';
        if (this.inTable(i)) await this.desc(session, i);
        if (onEach) onEach(i);
      }
      return this.items;
    }
    // fix-344-4: a mode or step-top change moves a live range, and a list row's choices with it (SET_DESC sends those
    // of the live range). fix-344-5: only the table's live rows are read again (two requests, not one per row over
    // Bluetooth). A list row whose range moved reads its choices again, so choice n is still
    // value min + n. One pass at a time, the last state given wins; resolves to the rows that moved, to draw again.
    rebound(session, state) {
      if (this.boundAt === undefined || !state) return Promise.resolve([]);
      this.boundWant = state;
      if (!this.bounding) this.bounding = this.reboundPass(session).finally(() => { this.bounding = null; });
      return this.bounding;
    }
    async reboundPass(session) {
      const moved = new Map();
      try {
        for (let key; (key = boundKey(this.boundWant)) !== this.boundAt;) {
          this.boundAt = key;
          for (const i of this.items) {
            if (!this.inTable(i) || (i.kind !== 1 && i.kind !== 2) || !liveOf(i.item)) continue;
            const s = await session.request(T.SET_GET, { item: i.item }, [T.SETTING]), b = [s.min, s.max].join('/');
            if (b !== i.bound && i.kind === 1) await this.desc(session, i);   // its choices first, then the range they are for
            this.apply(s);
            if (b === i.bound) continue;
            i.bound = b;   // after its choices: one lost reply, and the next pass reads them again
            moved.set(i.item, i);
          }
        }
      } catch (e) { this.boundAt = null; throw e; }   // read again at the next state
      return [...moved.values()];
    }
    apply(s) { const i = this.byId.get(s.item); if (i) i.value = s; return i || null; }
    // stop-takes-back: a row of STARTERS switched on from off lets the radio transmit by itself, so the one stop takes the
    // change back while it waits. Off by the value read, or by an off asked for and not answered yet (offs). A
    // beacon's on always counts: the Stop's own off goes ahead of the queue, and what waits would switch it on again.
    starts(item, on) {
      const id = STARTERS.get(item), i = this.byId.get(item);
      return on && id && (id === 'beacon' || this.offs.has(item) || !(i && i.value && i.value.value)) ? { start: id } : undefined;
    }
    ask(session, type, fields, on) {
      const item = fields.item, p = session.request(type, fields, [T.SETTING], undefined, this.starts(item, on)).then(s => this.apply(s), setWhy);
      if (on || !STARTERS.has(item)) return p;
      this.offs.set(item, (this.offs.get(item) || 0) + 1);
      return p.finally(() => { const n = this.offs.get(item) - 1; if (n) this.offs.set(item, n); else this.offs.delete(item); });
    }
    step(session, item, steps) { return this.ask(session, T.SET_STEP, { item, steps }, steps > 0); }
    // An action row (kind 5, link-fix): a step runs it, or the radio asks first (SETTING flag ASK, its text
    // what the action does, such as Import channels replacing every channel); confirm(text) decides, and
    // a second step within 15 s runs it. Null when not confirmed.
    async run(session, item, confirm) {
      const i = await this.step(session, item, 1);
      if (!i || !i.value || !(i.value.flags & O.SF.ASK)) return i;
      if (!(await confirm(i.value.text))) return null;
      return this.step(session, item, 1);
    }
    shownValue(i, x, back) { return shownValue(i, x, back); }   // a number row's value as shown, or back to stored
    // What a row's field holds: a list's value kept to the range its choices cover (in FM the radio keeps a stored Tune
    // power of 30 watts, 0, under the list's lowest, 5), so the list is never blank
    fieldValue(i) {
      const v = i.value;
      if (i.kind === 6) return v.text;
      return String(i.kind === 2 ? shownValue(i, v.value) : i.kind === 1 ? Math.min(v.max, Math.max(v.min, v.value)) : v.value);
    }
    set(session, item, value) { return this.ask(session, T.SET_VALUE, { item, value }, !!value); }
    // The control a row gets (A-9): a list row with its choices a select (each option's value min + its index), a
    // number row a stepper with a field to type in, on/off and a list without choices the step buttons, an action row
    // Run (or its view: ACTION_ROWS), a text row its field, an info row none. A TX row's select and typed value wait for its Set button (a closed
    // select's arrow keys would change it at each press); any other sets on change.
    controlOf(i) {
      const v = i.value, needsSet = !!i.tx;
      if (i.kind === 1 && v && i.desc && i.desc.choices.length) return { kind: 'select', needsSet, options: i.desc.choices.map((text, n) => ({ value: v.min + n, text })).filter(o => o.text !== NO_CHOICE) };
      if (i.kind === 2) {   // its range and step as shown: what the user sees is what they type
        const mul = mulOf(i.item), rev = revOf(i.item);   // a reversed row shows 0 to hi - lo
        return { kind: 'number', needsSet, min: v ? (rev ? 0 : v.min) * mul : 0, max: v ? (rev ? v.max - v.min : v.max) * mul : 0, step: ((i.desc && i.desc.step) || 1) * mul, unit: i.desc ? i.desc.unit : '' };
      }
      if (i.kind === 1 || i.kind === 3) return { kind: 'steps', needsSet };   // a TX row's step asks first (stepButton)
      if (i.kind === 5) return ACTION_ROWS[i.item] || { kind: 'run' };
      if (i.kind === 6) return { kind: 'text', needsSet: true };
      return { kind: 'none' };
    }
    // A row's select or typed value changed (how 'change') or its Set button was pressed (how 'set'). Returns { item,
    // sent, ok, wait, error }: wait for a TX row on change (nothing sent); a value that is not a whole number is not
    // sent; a number row takes the value as shown, refused here with its range when out of it; a typed value off the
    // row's steps is sent as the nearest step only when confirm(nearest as shown) says yes, else not sent, with rounded
    // that value (#77 round 4); a refusal reads the row again, so its control can show what the radio holds, and error
    // is the radio's reason.
    async change(session, item, raw, how, confirm) {
      const i = this.byId.get(item), c = i ? this.controlOf(i) : { kind: 'none' };
      if (c.kind !== 'select' && c.kind !== 'number') return { item: i || null, sent: false, ok: false, error: 'this row takes no value' };
      if (how !== 'set' && c.needsSet) return { item: i, sent: false, ok: true, wait: true };
      const t = String(raw).trim(), v = Number(t);
      if (!t || !Number.isInteger(v)) return { item: i, sent: false, ok: false, error: 'not a whole number' };
      if (c.kind === 'number' && (v < c.min || v > c.max)) return { item: i, sent: false, ok: false, error: 'out of range: ' + c.min + ' to ' + c.max + c.unit };
      const stored = c.kind === 'number' ? shownValue(i, v, true) : v;
      if (c.kind === 'number' && shownValue(i, stored) !== v) {
        const near = shownValue(i, stored);
        if (!(confirm && await confirm(near + c.unit))) return { item: i, sent: false, ok: false, rounded: near, error: 'not one of its steps: the nearest is ' + near + c.unit };
      }
      try { await this.set(session, item, stored); return { item: i, sent: true, ok: true }; } catch (e) {
        await this.refresh(session, item).catch(() => null);
        return { item: i, sent: true, ok: false, error: errorText(e) };
      }
    }
    // A row's - or + button, dir 1 or -1 (#77 round 4: on a TX row they skipped Set). A TX row with a select or a number
    // field: nothing is sent; returns { wait, shown }, the field's next value as shown, from now (the field's value, not
    // sent yet perhaps; the radio's when empty), kept in range, for its Set button to send. A TX row without a field
    // (on/off, a list without choices) steps only when confirm(the value it holds) says yes, else { declined }. Any
    // other row steps at once. A radio's refusal throws, as step does.
    async stepButton(session, item, dir, now, confirm) {
      const i = this.byId.get(item), c = i ? this.controlOf(i) : { kind: 'none' };
      if (!i || !i.value || !['select', 'number', 'steps'].includes(c.kind)) return { item: i || null, sent: false, ok: false, error: 'this row takes no step' };
      if (c.needsSet && c.kind !== 'steps') {
        const t = String(now === undefined || now === null ? '' : now).trim(), n = Number(t), typed = t !== '' && Number.isFinite(n);
        let shown;
        if (c.kind === 'select') {
          const vals = c.options.map(o => o.value);
          let k = typed ? vals.indexOf(n) : -1;
          if (k < 0) k = vals.indexOf(i.value.value);
          shown = vals[Math.min(vals.length - 1, Math.max(0, k + dir))];
        } else {   // from the field's value on the row's steps, one step, back on the steps and in range
          const from = shownValue(i, typed ? n : shownValue(i, i.value.value), true);
          shown = shownValue(i, shownValue(i, shownValue(i, from) + dir * c.step, true));
        }
        return { item: i, sent: false, ok: true, wait: true, shown };
      }
      if (c.needsSet && !(confirm && await confirm(i.value.text))) return { item: i, sent: false, ok: false, declined: true };
      await this.step(session, item, dir);
      return { item: i, sent: true, ok: true };
    }
    setText(session, item, text) { return session.request(T.SET_TEXT, { item, text }, [T.SETTING]).then(s => this.apply(s)); }   // a text row (kind 6)
    // UHSDR's own groups: under "UHSDR menu", or at the top from a radio without the table
    groups() { const u = this.uhsdr(); return this.items.filter(i => i.kind === 0 && (i.parent === 0 || (u && i.parent === u)) && i.item !== u && !this.tableGroup(i)); }
    children(parent) { return this.items.filter(i => i.parent === parent && i.kind !== 0); }
    path(i) { const p = this.byId.get(i.parent); return p ? p.label + ' / ' + i.label : i.label; }
    // Items whose label, group or value text holds every word of the query.
    search(q) {
      const words = String(q || '').toLowerCase().split(/\s+/).filter(Boolean);
      return this.items.filter(i => i.kind !== 0 && words.every(w => (this.path(i) + ' ' + (i.value ? i.value.text : '')).toLowerCase().includes(w)));
    }
    backup() {
      return this.items.filter(i => valued(i) && i.value).map(i => ({ item: i.item, label: this.path(i), value: texted(i) ? 0 : i.value.value, text: texted(i) ? rowText(i) : i.value.text, ...(texted(i) ? { kind: 6 } : {}) }));
    }
    levelsOn() { const i = this.byId.get(CHAN_LEVELS); return !!(i && i.value && i.value.value); }
    // Runs fn with Channel levels off, so that the level rows are the radio's own and not a channel's, then puts it back on.
    // Gives what fn gave; throws when it can't be turned off, with fn not run; left: called when it can't be put back.
    async ownLevels(session, fn, left) {
      await this.set(session, CHAN_LEVELS, 0);
      try {
        for (const item of LEVELS) if (this.byId.has(item)) await this.refresh(session, item);
        return await fn();
      } finally {
        try { await this.set(session, CHAN_LEVELS, 1); } catch (e) { left(errorText(e)); }
      }
    }
    // A copy of the settings: { list, note }. On a channel with levels of its own the radio's are asked for, which takes control.
    async copy(session, control) {
      if (!this.levelsOn()) return { list: this.backup(), note: '' };
      let note = '';
      try {
        if (!control) throw new Error('ask for control first');
        const list = await this.ownLevels(session, () => this.backup(), why => { note = ' Channel levels is off now and could not be turned on again: ' + why + '.'; });
        const row = list.find(s => s.item === CHAN_LEVELS);
        if (row) { row.value = 1; row.text = 'on'; }
        return { list, note };
      } catch (e) {
        return { list: this.backup(), note: ' Channel levels is on: if a channel is in use, this file has its volume, gains and squelch, not the VFO\'s (' + errorText(e) + ').' };
      }
    }
    // A backup's setting on this radio: by id (a table row's id is stable; another's when its label matches too),
    // else by label, so a file from before the table finds its rows.
    match(s) {
      const low = x => String(x).toLowerCase(), i = this.byId.get(s.item);
      if (i && valued(i) && (this.inTable(i) || low(this.path(i)) === low(s.label))) return i;
      const last = low(String(s.label).split(' / ').pop());
      return this.items.find(x => valued(x) && low(this.path(x)) === low(s.label))
        || this.items.find(x => valued(x) && this.inTable(x) && low(x.label) === last) || null;
    }
    // A restore that would let the radio transmit by itself (STARTS_TX): VOX on, its level up from 0 (off) or lower, a
    // beacon on or more often. It is taken as a TX setting, with a tick of its own.
    // vox: VOX is on, or the file turns it on.
    startsTx(i, value, vox) { const f = STARTS_TX.get(String(i.label).toLowerCase()); return !!f && f(value, i.value.value, vox); }
    changesCrypt(i, value) { const f = CRYPT.get(String(i.label).toLowerCase()); return !!f && f(value, i.value.value); }
    voxIn(list) {
      const isVox = i => !!i && ['vox', 'vox_en'].includes(String(i.label).toLowerCase());
      return this.items.some(i => isVox(i) && i.value && !!i.value.value) || list.some(s0 => { const s = this.alias(s0); return isVox(this.match(s)) && Number(s.value) !== 0; });
    }
    // What a restore would change: [{ item, label, before, after, tx, own, auto, crypt, restart }], after the value that is
    // sent as the radio words it, never the file's words; tx, one that waits for a tick; own, for a tick of its own: auto,
    // one that can transmit by itself, or crypt, Crypt going off or changing its key; items this radio lacks in
    // missing; rows numbered otherwise in the file's version in moved; an older version's watts in older; rows whose words and value disagree in refused.
    // A version 1 setting whose UHSDR item went with the table, as the table's row (V1); else as it came.
    // By its old name even when a row has the same one now: Hop start was in Hz there, and is in kHz.
    alias(s) {
      const i = this.match(s);
      if (i && (i.item === s.item || low(this.path(i)) === low(s.label))) return s;
      const a = V1.get(String(s.label).split(' / ').pop().toLowerCase());
      return a ? { ...s, item: a[0] < 0x1000 ? 0x4000 + a[0] : a[0], value: a[1] ? a[1](s.value) : s.value } : s;
    }
    plan(list) {
      const lv = this.levelsOn(), level = i => lv && LEVELS.has(i.item);   // what these rows show may be a channel's: set whatever they show
      const preamp = list.some(s0 => { const s = this.alias(s0), i = this.match(s); return !!i && i.item === PREAMP && !!i.value && (level(i) || Number(s.value) !== i.value.value); });   // the file changes it
      const out = [], missing = [], clamped = [], refused = [], moved = [], older = [], vox = this.voxIn(list), newer = list.some(s => s.item === POWER_WATTS);   // no version with it counts Tune power from 25
      for (const s0 of list) {
        const s = this.alias(s0), i = this.match(s);
        if (i && CLOCK_ROWS.has(i.item)) continue;
        if (!i || !valued(i) || !i.value || texted(i) !== (s.kind === 6)) { missing.push(s); continue; }
        if (texted(i)) {
          const now = rowText(i), text = String(s.text || '');
          if (now !== text) out.push({ item: i.item, label: this.path(i), before: now || 'empty', after: text || 'empty', settext: text, tx: i.tx, own: false, auto: false, crypt: false, restart: i.restart });
          continue;
        }
        const n = typeof s.value === 'string' && s.value.trim() !== '' ? Number(s.value) : s.value;
        if (typeof n !== 'number' || !Number.isFinite(n)) { missing.push(s); continue; }
        // a timer this radio doesn't have (2 min and up, to test.14): left out, never clamped to its top, which is "off"
        if (i.item === TX_TIMER && n > i.value.max) { missing.push(s); continue; }
        // the words of a version 1 row that went to another row with its value turned round (V1) are not this row's
        if ((s !== s0 && i.item === TUNE_POWER) || movedSince(i, n, s.text, newer)) { moved.push({ item: i.item, label: this.path(i) }); continue; }
        if (s === s0 || s.value === s0.value) if (disagrees(i, n, s.text, s !== s0)) { refused.push({ item: i.item, label: this.path(i) }); continue; }
        // watts from a build with the Low power row: on a band not measured it keyed the step, which the file has not; here they are watts. Only less than the watts in use
        if (i.item === POWER_WATTS && n > 0 && !(n < i.value.value) && list.some(o => o.item === LOW_POWER)) { if (n !== i.value.value) older.push({ item: i.item, label: this.path(i) }); continue; }
        if (n === i.value.value && !level(i)) continue;   // as the radio stores it, out of the mode's live range or not (Tune power's 0 in FM)
        if (i.item === RF_GAIN && preamp) {   // held to the range the radio gives after its new preamp: restore()
          const after = wordsOf(i, n);
          out.push({ item: i.item, label: this.path(i), before: i.value.text, after: after === null ? 'stored value ' + n : after, value: n, clamped: null, tx: i.tx, own: false, auto: false, crypt: false, restart: i.restart, live: true, vfo: level(i) });
          continue;
        }
        if (i.item === POWER_WATTS && n > 0 && n < 10 && !this.byId.get(POWER_PCT)) { missing.push(s); continue; }   // watts-app
        if (i.kind === 1 && i.desc && i.desc.choices && i.desc.choices[n - i.value.min] === NO_CHOICE) { missing.push(s); continue; }   // freedv-out
        // a choice this radio's list hasn't got (A-CALL's Feld Hell on an older build): left out, never turned into its last one
        if (i.desc && i.desc.choices && i.desc.choices.length && n > i.value.max) { missing.push(s); continue; }
        // fix-214-lo-2: a saved value outside the radio's live range (a Tune power of 0 in FM, where the radio keeps
        // 5 to 30) is sent clamped to that range, as the radio would hold it, and reported as clamped, not as missing
        const lo = i.value.min, hi = i.value.max, v = n < lo ? lo : n > hi ? hi : n;
        const to = v === n ? null : i.kind === 1 && i.desc && i.desc.choices && i.desc.choices[v - lo] !== undefined ? i.desc.choices[v - lo] : String(numberOf(i, v));
        if (to !== null) clamped.push({ item: i.item, label: this.path(i), saved: String(numberOf(i, n)), to, change: i.value.value !== v });
        const auto = this.startsTx(i, v, vox), crypt = this.changesCrypt(i, v), own = auto || crypt, after = wordsOf(i, v);
        if (i.value.value !== v || level(i)) out.push({ item: i.item, label: this.path(i), before: i.value.text, after: after === null ? 'stored value ' + v : after, value: v, clamped: to, tx: i.tx || own, own, auto, crypt, restart: i.restart, vfo: level(i) });
      }
      const at = id => out.findIndex(c => c.item === id), p = at(PREAMP), g = at(RF_GAIN);
      if (g >= 0 && p > g) out.splice(g, 0, ...out.splice(p, 1));   // preamp B holds RF gain to 48, so the preamp goes first (Aram, #414)
      // app-noise: the radio takes no DSP mode in FM, so it is set while the radio is out of FM: before a Mode that goes there, after one that leaves
      const d = at(DSP_MODE), m = at(O.MODE_ROW);
      if (d >= 0 && m >= 0) { const [c] = out.splice(d, 1), k = at(O.MODE_ROW); out.splice(FM_ROWS.includes(out[k].value) ? k : k + 1, 0, c); }
      return { changes: out, missing, clamped, refused, moved, older };
    }
    // Sets each change; TX-related ones only when withTx, or withTx(change) when it is a function. Returns { done, skipped, crypt, errors: [{ label, error }],
    // held: [{ label, text }] }: crypt, the names of the Crypt rows among the skipped; held, a value the radio took as another (the range moved since the plan), and what it holds.
    // After a Stop the rest goes on, but for the rows that let the radio transmit by itself: those are among the errors.
    async restore(session, plan, withTx) {
      const r = { done: 0, skipped: 0, crypt: [], errors: [], held: [] };
      const own = plan.changes.filter(c => c.vfo), rest = plan.changes.filter(c => !c.vfo && c.item !== CHAN_LEVELS), last = plan.changes.filter(c => c.item === CHAN_LEVELS);
      if (!own.length || !this.levelsOn()) { await this.put(session, [...own, ...rest, ...last], withTx, r); return r; }
      // the levels with Channel levels off, so that they are the VFO's, whatever channel is in use
      try { await this.ownLevels(session, () => this.put(session, own, withTx, r), why => r.errors.push({ label: 'Channel levels', error: 'left off: ' + why })); }
      catch (e) { for (const c of own) r.errors.push({ label: c.label, error: errorText(e) }); }
      await this.put(session, [...rest, ...last], withTx, r);
      return r;
    }
    async put(session, changes, withTx, r) {
      const stopped = () => (session ? session.stops : 0), stops = stopped(), gone = () => !!session && session.connected === false;
      for (const c of changes) {
        if (c.tx && !(typeof withTx === 'function' ? withTx(c) : withTx)) { r.skipped++; if (c.crypt) r.crypt.push(String(c.label).split(' / ').pop()); continue; }
        if (gone()) { r.lost = (r.lost || 0) + 1; continue; }   // the link went: nothing refused these
        if (stopped() !== stops && (c.auto || this.starts(c.item, c.value))) { r.errors.push({ label: c.label, error: 'Cancelled before it was sent.' }); continue; }
        try {
          let v = c.value;
          if (c.live) { const m = (await this.refresh(session, c.item)).value; v = Math.max(m.min, Math.min(m.max, v)); if (m.value === c.value) { r.done++; continue; } }
          const i = await (c.settext === undefined ? this.set(session, c.item, v) : this.setText(session, c.item, c.settext));
          if (c.settext === undefined && i && i.value && i.value.value !== c.value) r.held.push({ label: c.label, text: i.value.text }); else r.done++;
        } catch (e) { if (gone()) r.lost = (r.lost || 0) + 1; else r.errors.push({ label: c.label, error: errorText(e) }); }
      }
    }
  }
  // fix-66-4 (Q10): ERROR 3's detail on SET_VALUE and SET_STEP, the reason a power row was refused (protocol.md §5)
  const SET_WHY = { 1: 'the power in watts is over the watt protection', 2: 'the watt protection is under the power in watts', 3: 'it turns on only at the radio: Settings, Transmit' };
  // the rows that make the radio transmit by itself or on a program's word (settings-table.js), by the one stop's names:
  // CW beacon, APRS beacon, VOX, KISS TNC, PTT by USB RTS
  const STARTERS = new Map([[0x101F, 'beacon'], [0x4220, 'beacon'], [0x41FA, 'vox'], [0x4224, 'kiss'], [0x4199, 'rts']]);
  function setWhy(e) { if (e && e.code === 3 && SET_WHY[e.detail]) e.why = SET_WHY[e.detail]; throw e; }
  // The action rows a step over the link never runs: each opens a page on the radio, and menuwalk.c mw_action_step answers
  // ERROR 3. The app's own view of it (nav.js addr, at: the section in it), or none for Reset store.
  const ACTION_ROWS = {
    0x1001: { kind: 'view', addr: 'operate/cw', text: 'Open CW' },
    0x103D: { kind: 'view', addr: 'settings/radio', at: 'tmem', text: 'Open Tuner memory' },
    0x1002: { kind: 'view', addr: 'radio/update', text: 'Open Update' },
    0x1015: { kind: 'view', addr: 'operate/satellites', text: 'Open Satellites' },
    0x1032: { kind: 'none', note: 'on the radio only' },
  };
  // The mouse wheel over a number field with focus would change it: never (A-9). Returns whether it was stopped.
  function wheelGuard(ev, active) {
    if (!ev || !ev.target || ev.target.type !== 'number' || ev.target !== active) return false;
    ev.preventDefault();
    return true;
  }
  function errorText(e) { return e && e.why ? e.why : e && e.code !== undefined && O.ERRORS[e.code] ? O.ERRORS[e.code] : (e && e.message) || String(e); }

  const C = root.OprotoChan || require('./channels.js');
  // A settings backup, or the channel backup with the settings beside its channels.
  function backup(settings, radio, channelFile, list = settings.backup()) {
    const sum = C.crc32(JSON.stringify(list));
    if (channelFile) return JSON.stringify(Object.assign(JSON.parse(channelFile), { settings: list, settings_checksum: sum }), null, 1);
    return JSON.stringify({ format: 'pmr171-settings', version: 2, model: radio.model, variant: radio.variant, settings: list, settings_checksum: sum }, null, 1);
  }
  // Reads either file; throws with a plain reason.
  function readBackup(text, radio) {
    let b;
    try { b = JSON.parse(text); } catch (e) { throw new Error('This file is not a backup: it is not JSON.'); }
    if (!b || !['pmr171-settings', 'pmr171-channels'].includes(b.format)) throw new Error('This file is not a backup.');
    if (!Array.isArray(b.settings)) throw new Error('This backup holds no settings.');
    if (C.crc32(JSON.stringify(b.settings)) !== b.settings_checksum) throw new Error('The backup\'s checksum does not match: the file was changed or cut short.');
    if (b.model !== radio.model) throw new Error('This backup is from model ' + b.model + ' and this radio is model ' + radio.model + '.');
    return b.settings;
  }

  // The front panel by model and board variant, as HELLO_ACK gives them (oproto.c:484): the PMR-171 is model 6
  // (pmr171_rfpath_glue.h), variant 0 (pmr171_oproto_glue.c:1587); the TBR-119 and Q900 get their rows here later.
  // Each block is drawn as on the radio, row by row (docs/hardware-reference.md, Front panel). A name in O.KEYS
  // (oproto.h enum oproto_key) is a key the link carries; ENCODER is the knob's turn, drawn as its own buttons. Any
  // other name has no KEY id: SPLIT, R/X, DSP, A/B, '.' and the four keys with no firmware name (power, PTT, TUNE, NR;
  // by count codes 11, 14, 16 and 30 in keys_map.c, which is which not known). A/B and SPLIT go by VFO_KEYS, R/X, NR,
  // DSP and '.' by APP_KEYS (both below); Power and TUNE are drawn and do nothing. TUNE
  // keys up and the link never carries it. PTT has no KEY id either: its key goes on #ptt's path (the PTT message).
  // pressOnly: keys the app sends as a short press only, never a HOLD, each with why: their long press on the radio
  // can transmit or change TX (the owner, 17 Dec 2026). On the PMR-171, the long press of 1 to 4 starts that A-CALL
  // slot (UK_A_AUTOCALL, firmware/uikeys/uikeys.c), which sends after A-CALL's own TX check; PA's switches the TX lock.
  // side: the side of the screen a block sits on in the dashboard (face.js sides). captions: the keys that show the
  // radio's state under their label, by kind (face.js caption): the band, the mode, the filter, the power, RIT or XIT, NR.
  // onScreen: the linked keys whose press opens a list, a panel, the width or the frequency entry on the radio's own
  // screen (firmware/uikeys/uikeys.c map_main), which the link doesn't carry.
  const PANELS = {
    '6/0': { name: 'PMR-171', pressOnly: {
      1: 'its long press starts A-CALL slot 1, which can transmit', 2: 'its long press starts A-CALL slot 2, which can transmit',
      3: 'its long press starts A-CALL slot 3, which can transmit', 4: 'its long press starts A-CALL slot 4, which can transmit',
      PA: 'its long press switches the TX lock' }, captions: { BAND: 'band', MODE: 'mode', BW: 'filter', PA: 'power', RX: 'rx', NR: 'nr' },
      onScreen: ['BAND', 'MODE', 'BW', 'AF', 'RF', 'PA', 'MENU', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'], blocks: [
      { label: 'Keys left of the screen', side: 'left', rows: [['POWER', 'BAND', 'SPLIT'], ['1', '2', '3'], ['4', '5', '6'], ['7', '8', '9'], ['PTT', '0', '.']] },
      { label: 'Keys right of the screen', side: 'right', rows: [['AF', 'RF', 'RX'], ['MODE', 'UP', 'TUNE'], ['LEFT', 'MENU', 'RIGHT'], ['AB', 'DOWN', 'NR'], ['DSP', 'PA', 'BW']] },
      { label: 'Tuning knob, beside R/X', side: 'right', knob: true, rows: [['KNOB']] },
    ] },
  };
  const KEY_LABELS = { KNOB: 'Knob press', POWER: 'Power', RX: 'R/X', AB: 'A/B', UP: 'Up', DOWN: 'Down', LEFT: 'Left', RIGHT: 'Right' };
  // radio: { model, variant } from HELLO_ACK; null for a model and variant with no table (no panel is shown)
  function panelFor(radio) { return (radio && PANELS[radio.model + '/' + radio.variant]) || null; }
  const keyLabel = name => KEY_LABELS[name] || name;
  // A key the app can press: the link has an id for it (the knob's turn is not a key)
  const keyLinked = name => name in O.KEYS && name !== 'ENCODER';
  // What a key with no link id says on hover
  // A key the app may hold on this radio: linked, and not short press only in its table (none with no table)
  function keyHolds(radio, name) { const p = panelFor(radio); return !!p && keyLinked(name) && !(p.pressOnly && name in p.pressOnly); }
  // What a short-press-only key says on hover; null for one the app may hold
  function holdNote(radio, name) {
    const p = panelFor(radio), why = p && p.pressOnly && p.pressOnly[name];
    return why ? keyLabel(name) + ': a short press only from the app; ' + why + '.' : null;
  }
  // How long the app waits for a HOLD's answer: the radio answers at its long press (1000 ms, firmware/keys/keys.c
  // long_ms) or when the key is let go, and lets go itself after 5 s with no release (docs/protocol.md, Keys).
  const HOLD_MS = 6000;
  // Keys with no KEY id that VFO_CTL (cap bit 21) does instead, and what each says on hover
  const VFO_KEYS = { AB: 'A/B: switch to the other VFO. A=B, the key held, is in the frequency\'s popup.', SPLIT: 'SPLIT: transmit on the other VFO, on or off.' };
  // Keys with no KEY id that the app's own controls do (window.pmrAppKeys: app.js and noise-ui.js), and what each says on hover
  const APP_KEYS = {
    RX: 'R/X: RIT, then XIT, then off, at the offsets last on. Held: the RIT and XIT boxes.',
    NR: 'NR: noise reduction on or off. Held on the radio it steps the screen layout; here that is Screen layout in Settings.',
    DSP: 'DSP: opens the DSP panel. Held: NR, the notches and TONE off; held again, back on.',
    '.': 'Point: types a point in the app\'s frequency box. It does not reach an entry begun with the digit keys, which is on the radio.',
  };
  // The one line on the keys whose press shows only on the radio's own screen
  function screenLine(p) {
    const keys = p.onScreen.filter(n => !/^\d$/.test(n)).map(keyLabel);
    return keys.join(', ') + ' and the digits open something only the radio\'s own screen shows: look there.';
  }
  const keyNote = name => name === 'POWER' ? 'Power: only the button on the radio turns it on again, so the app has no key for it.'
    : name === 'PTT' || name === 'TUNE' ? keyLabel(name) + ' keys up the radio; the app has no key for it.'
    : keyLabel(name) + ': the app has no link id for this key yet, so it does nothing.';

  // The front panel: press, hold and release by the key map's names, and the tuning encoder.
  class Panel {
    // held: each key whose HOLD went or waits to go, until its release; tags: each such key's HOLD request tag
    constructor(session) { this.session = session; this.held = new Set(); this.tags = new Map(); }
    send(name, action, steps, opts) {
      if (!(name in O.KEYS)) return Promise.reject(new Error('No key ' + name));
      return this.session.request(T.KEY, { key: O.KEYS[name], action, steps: steps || 0 }, [T.KEY_DONE], undefined, opts);
    }
    press(name) { return this.send(name, O.KeyAction.PRESS); }
    // Held from the moment HOLD is asked for, not from its answer, so a release always follows it.
    hold(name) {
      if (!(name in O.KEYS)) return Promise.reject(new Error('No key ' + name));
      if (!keyHolds(this.session.radio, name)) return Promise.reject(new Error(keyLabel(name) + ' takes a short press only from the app.'));
      const tag = { name }, first = this.tags.get(name);
      this.tags.set(name, tag); this.held.add(name);
      return this.send(name, O.KeyAction.HOLD, 0, { ms: HOLD_MS, tag }).catch(e => {
        if (this.tags.get(name) === tag) {   // refused or never answered
          if (e.code === 7 && first) this.tags.set(name, first);   // busy, our first HOLD still runs: it still needs its release
          else { this.tags.delete(name); this.held.delete(name); }
        }
        throw e;
      });
    }
    // A HOLD not yet sent is dropped; one sent and still unanswered gets its RELEASE at once, past the queue (the
    // radio then answers the HOLD at once: docs/protocol.md, KEY_DONE); else RELEASE takes its turn.
    release(name) {
      this.held.delete(name);
      const tag = this.tags.get(name);
      this.tags.delete(name);
      if (tag && !tag.sent) { tag.cancelled = true; return Promise.resolve(null); }
      const p = this.session.pending;
      if (tag && p && p.tag === tag) {
        const seq = this.session.send(T.KEY, { key: O.KEYS[name], action: O.KeyAction.RELEASE, steps: 0 });
        return seq < 0 ? Promise.reject(new Error('Not connected.')) : Promise.resolve(null);
      }
      return this.send(name, O.KeyAction.RELEASE);
    }
    turn(steps) { return this.send('ENCODER', O.KeyAction.TURN, steps); }
    releaseAll() { return Promise.all([...this.held].map(n => this.release(n).catch(() => null))); }
  }

  // The front panel's buttons, without the page: a click presses the key; the main button held down HOLD_AFTER_MS
  // holds it until let go. act(what, name): 'press', 'hold', 'release', or 'releaseAll' (no name) when every key is
  // let go at once. clock: { setTimeout, clearTimeout }, a fake one in tests.
  const HOLD_AFTER_MS = 500;
  class PanelButtons {
    constructor(act, clock) {
      this.act = act; this.keys = new Map();
      this.clock = clock || { setTimeout: (f, ms) => setTimeout(f, ms), clearTimeout: t => clearTimeout(t) };
    }
    // b: the button (addEventListener, setPointerCapture); canHold: false for a short-press-only key (keyHolds).
    // Each button keeps its own timer and hold, so with two fingers on the panel each key's release is sent.
    // A key bound again (the panel redrawn) first loses the old button's timer, so a hold the old button started on its
    // way out of the page never starts; the page calls letGoAll() before each redraw, which also lets go of a held one.
    bind(b, name, canHold) {
      const k = { timer: null, held: false, wasHeld: false }, c = this.clock, old = this.keys.get(name);
      if (old && old.timer !== null) { c.clearTimeout(old.timer); old.timer = null; }
      this.keys.set(name, k);
      const stop = () => { if (k.timer !== null) c.clearTimeout(k.timer); k.timer = null; };
      const up = () => { stop(); if (k.held) { k.held = false; this.act('release', name); } };
      b.addEventListener('pointerdown', e => {
        if (e.button !== 0) return;   // the main button only: a right click or a pen's barrel button holds nothing
        k.wasHeld = false; stop();
        if (!canHold) return;
        // The capture is taken only when the hold starts: before that, a mouse that slides off fires pointerleave and
        // cancels the key, and its click lands elsewhere. Once held, the capture keeps the release on this button.
        // A capture refused means the pointer is gone: no hold then, as nothing would surely let it go.
        const id = e.pointerId;
        k.timer = c.setTimeout(() => {
          k.timer = null;
          try { b.setPointerCapture(id); } catch (_) { return; }
          k.held = k.wasHeld = true; this.act('hold', name);
        }, HOLD_AFTER_MS);
      });
      for (const ev of ['pointerup', 'pointerleave', 'pointercancel', 'lostpointercapture']) b.addEventListener(ev, up);
      // The click that ends a hold is not a press. A keyboard's click (detail 0: Enter or Space) always is: after a
      // finger slides off a held button no click comes, and wasHeld would otherwise eat the next key press.
      b.addEventListener('click', e => { const ends = k.wasHeld && e.detail !== 0; k.wasHeld = false; if (!ends) this.act('press', name); });
    }
    // Every button let go at once (focus or control lost, the page hidden, the link closed, the panel about to be
    // redrawn): no RELEASE each, one releaseAll for the lot
    letGoAll() {
      for (const k of this.keys.values()) { if (k.timer !== null) this.clock.clearTimeout(k.timer); k.timer = null; k.held = false; }
      this.act('releaseAll');
    }
    // A key's press given up before it is let go (a drag over the knob's cap): a hold not yet started never starts, a
    // started one is let go (and, as after any hold, its click is no press)
    cancel(name) {
      const k = this.keys.get(name);
      if (!k) return;
      if (k.timer !== null) this.clock.clearTimeout(k.timer);
      k.timer = null;
      if (k.held) { k.held = false; this.act('release', name); }
    }
    // win: the window (blur); doc: the page (hidden)
    watch(win, doc) {
      win.addEventListener('blur', () => this.letGoAll());
      doc.addEventListener('visibilitychange', () => { if (doc.hidden) this.letGoAll(); });
    }
    // session: each link's (access); every key let go when this page no longer has control
    follow(session) { session.on('access', f => { if (f.access !== O.Access.CONTROL) this.letGoAll(); }); }
  }

  const api = { Settings, Panel, PanelButtons, HOLD_AFTER_MS, panelFor, keyLabel, keyLinked, VFO_KEYS, APP_KEYS, screenLine, storedOnly, keyNote, keyHolds, holdNote, HOLD_MS, PANELS, backup, readBackup, errorText, descParse, wheelGuard, shownValue, leftOut, restored, pushedWords };
  root.OprotoSettings = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
