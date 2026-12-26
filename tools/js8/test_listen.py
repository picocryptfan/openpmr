# SPDX-License-Identifier: GPL-3.0-or-later
"""listen.py against a stand-in radio on a pty: never a real port (OPENPMR_TEST makes listen.py refuse one).
Usage: python3 -I -m pytest -q -o tmp_path_retention_policy=none tools/js8/test_listen.py"""
import argparse
import ast
import calendar
import glob
import gzip
import json
import os
import re
import resource
import select
import struct
import subprocess
import sys
import threading
import time
import tty

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
os.environ['OPENPMR_TEST'] = '1'
import js8_count  # noqa: E402
import js8_keep  # noqa: E402
import listen  # noqa: E402
from pmr171 import oproto  # noqa: E402

T = oproto.T
DATA = os.path.join(HERE, '..', '..', 'firmware', 'test', 'data')
HOME = {'rx_hz': 3700000, 'mode': 0}
MON0 = calendar.timegm((2026, 12, 21, 0, 0, 0))         # a Monday, 00:00 UTC


@pytest.fixture(scope='session')
def js8():
    return js8_count.load()


class Radio(threading.Thread):
    """The radio's side of the link, answering as the firmware does (oproto.c, opctl.c, pmr171_oproto_glue.c, the settings
    table), and a record of every frame that came. A link's unkey ends JS8's TX, never the radio's own PTT (unkeys False)."""
    CONTROL = {T.STATE_SET, T.SET_VALUE, T.FT8_CTL, T.FT8_CLOCK, T.JS8_CTL}     # oproto_needs_control: else ERROR 4

    def __init__(self, link):
        super().__init__(daemon=True)
        self.link, self.got, self.do = link, [], []
        self.st = dict(HOME, tx_hz=HOME['rx_hz'], flags=0, filter_hz=2700, power_dw=0)
        self.no_decoder_row = True             # True: as the firmware is, the Digital decoding row on no page
        self.rows = {listen.TX_LOCK: 0, listen.VOX: 0, listen.APRS_BEACON: 0, listen.KISS: 0, listen.CW_BEACON: 0, listen.DECODING: 1}
        self.lock_works, self.lock_error, self.auto, self.auto_shown, self.max_hz = True, False, 0, True, 60000000
        self.volts, self.temp, self.answers, self.opens, self.end = 13800, 250, True, 0, False
        self.usb_control, self.refuse, self.subs, self.pushed, self.ft8_on = 'allow', {}, set(), None, False
        self.closed, self.unkeys, self.release, self.caps = False, True, b'dev', listen.CAPS | oproto.CAP_JS8_TX
        self.caps2, self.booted, self.ended_by, self.dark = oproto.CAP2_DIAG, time.monotonic() - 1000, 0, False
        self.wspr = bytes(23) + b'\xff' * 4      # WSPR_STATE, off; None: it doesn't say. Sent with caps2's bit 6 alone
        self.voice, self.vband, self.heard0, self.dm0, self.picks, self.auto_side = 0, None, None, None, {}, None
        self.plug()
        self.start()

    def plug(self):
        self.fd, s = os.openpty()
        tty.setraw(s)
        name = os.ttyname(s)
        os.close(s)
        tmp = self.link + '.new'
        os.symlink(name, tmp)
        os.replace(tmp, self.link)
        self.dec, self.up, self.opens = oproto.Decoder(), False, self.opens + 1
        self.hello, self.access, self.subs = False, 0, set()

    def later(self, fn):
        self.do.append(fn)

    def push(self, m, seq=0, **f):
        self.raw(m, oproto.encode_payload(m, f), seq)

    def raw(self, m, p, seq=0):
        try:
            os.write(self.fd, oproto.frame(m, seq, p))
        except OSError:
            pass

    def state(self, seq=0):
        lock = listen.F_LOCK if self.rows[listen.TX_LOCK] else 0
        self.pushed = self.now()
        self.push(T.STATE, seq, **{**self.st, 'flags': self.st['flags'] & ~listen.F_LOCK | lock})

    def now(self):
        return dict(self.st), self.rows[listen.TX_LOCK]

    def ft8(self, seq=0):
        """FT8_STATE: the decoder, whether or not a page lists its row"""
        self.push(T.FT8_STATE, seq, mode=self.rows[listen.DECODING], clock=2, utc_ms=0)

    def set_access(self, access, reason, seq=0):
        self.access = access
        self.push(T.ACCESS, seq, access=access, reason=reason)

    def js8tx(self, seq=0, run=0):
        self.push(T.JS8_TX, seq, run=run, frame=0, frames=0, stop=0, flags=(self.auto if self.auto_shown else 0) << 1, hz=1500, wd_s=0, text='')

    def beacon(self, *head):
        """WSPR_STATE, after a change to its first bytes: run, flags, every"""
        if head:
            self.wspr = bytes(head) + self.wspr[len(head):]
        if self.caps2 & listen.CAP2_WSPR and self.wspr:
            self.raw(listen.WSPR_STATE, self.wspr)

    def drop(self, back=True):
        os.close(self.fd)
        self.fd, self.up = -1, False
        if back:
            self.plug()

    def restart(self, ended_by, **st):
        """the radio starts again: ended_by as DIAG says it (0 the power or somebody, 1 a fault, 2 the watchdog, 3 the rescue)"""
        self.booted, self.ended_by = time.monotonic() - 1, ended_by
        self.st.update(st)
        self.drop()

    # the sideband rules of master c13522bc1: pmr171_modekey_glue.c Now, DecSide, SideAt; uikeys.c uk_sb_rows
    def heard(self):
        d, m = self.rows[listen.DECODING], self.st['mode']
        return ('voice', m) if not d or m not in (0, 1) else ('js8' if 3 <= d <= 6 else 'dec%d' % d, 0)

    def look(self):
        h, m = self.heard(), self.st['mode']
        past = h != self.heard0 and m == self.dm0       # a decoder turned on or off over the link: its side is no pick
        if m in (0, 1) and h[0] == 'voice' and not (past and self.heard0[0] != 'voice'):
            self.voice, self.vband = m, listen.band(self.st['rx_hz'])
        if m in (0, 1) and h[0] != 'voice':
            if past:
                self.auto_side = h, m
            elif self.auto_side != (h, m):
                self.picks[h[0]], self.auto_side = m, None
        self.heard0, self.dm0 = h, m
        return h

    @staticmethod
    def ssb(hz):
        return 0 if hz < 10e6 and not 5.25e6 <= hz <= 5.45e6 else 1

    def dec_side(self, was):
        h, m = self.look(), self.st['mode']
        if h == was or m not in (0, 1):
            return
        if h[0] == 'voice':
            m = self.voice if self.vband == listen.band(self.st['rx_hz']) else self.ssb(self.st['rx_hz'])
        else:
            m = self.picks.get(h[0], 1)
            if h[0] not in self.picks:
                self.auto_side = h, m
        self.st['mode'] = self.dm0 = m

    def run(self):
        beat = 0
        while not self.end:
            while self.do:
                self.do.pop(0)()
            try:
                if not select.select([self.fd], [], [], 0.01)[0]:
                    raise BlockingIOError
                data = os.read(self.fd, 4096)
            except (OSError, ValueError):       # nothing to read, or nobody has the port open
                time.sleep(0.005)
                data = b''
            for m, seq, p in self.dec.feed(data):
                self.got.append((m, p))
                if self.answers:
                    self.answer(m, seq, oproto.decode_payload(m, p))
            if self.up and time.monotonic() > beat:
                beat = time.monotonic() + 0.02
                if self.pushed != self.now():           # the STATE stream: a change is pushed
                    self.state()
                if self.st['flags'] & 1:
                    self.raw(listen.TX_STATE, bytes(24))
                self.push(T.METERS, signal_dbm_x10=-900, fwd_dw=0, swr_x100=0, battery_mv=self.volts, pa_temp_x10=self.temp)

    def close_session(self):
        """5 s without a frame (rtsrule.h): only HELLO is taken from here, all else gets ERROR 5"""
        self.closed, self.up = True, False

    def switch(self, item, on=1):
        """a row changed at the radio, and its push"""
        self.rows[item] = on
        self.push(T.SETTING, item=item, flags=3, value=on, min=0, max=8, text='x')

    def answer(self, m, seq, f):
        def error(code):
            self.push(T.ERROR, seq, code=code, about_type=m, about_seq=seq, detail=0)
        tx = self.st['flags'] & 1
        if m == T.PING:
            self.push(T.PONG, seq, token=f['token'])
            return
        if (self.closed or not self.hello) and m not in (T.HELLO, T.BYE):
            return error(5)
        if self.access != 2 and (m in self.CONTROL or m == T.JS8_SEND and f['action']):
            return error(4)
        if self.refuse.get(m):                          # a plain ERROR to one request
            return error(self.refuse[m])
        if m == T.PTT:                                  # ends only what this link keyed: nothing here (opctl.c ptt)
            self.push(T.PTT_STATE, seq, on=0, reason=0, txcheck=0)
        elif m == T.BYE:
            self.hello, self.access, self.up, self.subs = False, 0, False, set()
        elif m == T.HELLO:
            self.closed, caps = False, self.caps
            self.hello, self.access, self.up, self.subs, self.ft8_on = True, 0, False, set(), False
            p = oproto.encode_payload(T.HELLO_ACK, dict(major=1, minor=6, max_payload=1024, model=1, variant=1, caps=caps, access=0))
            self.raw(T.HELLO_ACK, p + bytes([len(self.release)]) + self.release + struct.pack('<I', self.caps2), seq)
            self.ft8()
            self.js8tx()
            self.beacon()
        elif m == T.CONTROL:
            if f['want'] and not self.access and self.usb_control == 'busy':        # the other link has control
                return error(7)
            want = {'allow': 2, 'ask': 1, 'refuse': 0}[self.usb_control if self.usb_control != 'busy' else 'refuse']
            if not f['want']:
                self.set_access(0, 5)
            elif self.access:
                self.set_access(self.access, 0)
            else:
                self.set_access(want, {2: 1, 1: 0, 0: 2}[want])
            if self.access == 2:
                self.ft8()
                self.js8tx()
                self.beacon()
        elif m == T.SUBSCRIBE:
            self.subs.add(f['stream'])
            self.push(T.SUBSCRIBED, seq, **{k: f[k] for k in ('stream', 'rate', 'points')})
            self.up = True
        elif m == T.STATE_GET:
            self.state(seq)
        elif m == T.DIAG_GET:
            if not self.caps2:
                return error(1)
            w = [0] * 34                                # pmr171_oproto_glue.c diag_get: RSR, uptime, 8 of the last fault, 23 of pmr171_diag_t
            w[1], w[10], w[13], w[33] = int((time.monotonic() - self.booted) * 1000) & 0xFFFFFFFF, 0x44494147, 80 | self.dark << 8, self.ended_by
            self.push(T.DIAG, seq, section=0, arg=0, data=struct.pack('<34I', *w))
        elif m == T.STATE_SET:
            if tx:
                return error(7)                         # never while keyed (opctl_may_retune)
            if f['mask'] & 1 and f['rx_hz'] <= self.max_hz:
                self.st['rx_hz'] = self.st['tx_hz'] = f['rx_hz']
            mode = f.get('mode', self.st['mode'])
            if mode != self.st['mode']:                 # each mode has its own filter
                self.st['filter_hz'] = {0: 2400, 5: 12000}.get(mode, 2700)
            self.look()
            self.st['mode'] = 2 if mode == 3 else mode
            self.look()
            self.state(seq)
        elif m in (T.SET_GET, T.SET_VALUE):
            i = f['item']
            if i == listen.DECODING and self.no_decoder_row:
                return error(3)
            if i not in self.rows or self.refuse.get(i):        # on no page: MW_ERR_BAD
                return error(3)
            if m == T.SET_VALUE and i == listen.TX_LOCK and (self.lock_error or tx):    # a TX row while keyed
                return error(7)
            if m == T.SET_VALUE and (i != listen.TX_LOCK or self.lock_works):
                self.rows[i] = f['value']
            self.push(T.SETTING, seq, item=i, flags=1, value=self.rows[i], min=0, max=8, text='x')
        elif m == T.JS8_CTL:
            now, was = self.rows[listen.DECODING], self.look()
            self.rows[listen.DECODING] = f['mode'] + 2 if f['mode'] else 0 if 3 <= now <= 6 else now    # 0 ends JS8, not FT8
            self.dec_side(was)
            self.push(T.JS8_CTL, seq, **{k: f[k] for k in ('mode', 'offset_ms')})
            self.ft8_on = True
        elif m == T.FT8_CTL:
            was = self.look()
            self.rows[listen.DECODING] = f['mode']
            self.dec_side(was)
            self.ft8(seq)
        elif m == T.JS8_SEND:
            if f['action'] == 4:
                self.auto = f['value']
            elif not f['action'] and self.unkeys:
                self.st['flags'] &= ~1
            self.js8tx(seq)
        elif m == T.FT8_CLOCK:
            self.ft8(seq)

    def message(self, frames, text, slot=100, sub=0, hz=1000, **m):
        """a message's frames, one a slot, then the radio's joined text, with the first frame's slot (js8_join_add)"""
        for i, (chars, bits) in enumerate(frames):
            self.push(T.JS8_LIST, slot=slot + i, sub=sub, flags=1, lines=[dict(snr=-7, dt_cs=0, hz=hz, bits=bits, text=chars)])
        self.push(T.JS8_MSG, **{**dict(sub=sub, flags=0, snr=-7, hz=hz, slot=slot, cmd=255, num=0,
                                       **{'from': '', 'to': '', 'grid': ''}, text=text), **m})


class Rig:
    def __init__(self, tmp, js8, schedule='0000-2400 7.078 normal\n', **over):
        self.out, self.t = str(tmp / 'out'), MON0
        os.makedirs(self.out, exist_ok=True)
        self.radio = Radio(str(tmp / 'port'))
        a = argparse.Namespace(port=str(tmp / 'port'), out=self.out, lost_hours=24, min_volts=11.5, max_temp=50, until=None, restore=False, keep_messages=False, keep_free=0, unattended=False)
        for k, v in over.items():
            setattr(a, k, v)
        self.a, self.js8, self.sch = a, js8, listen.Schedule(schedule, 15)
        self.new()

    def new(self, restore=False):
        self.a.restore = restore
        self.r = listen.Runner(self.a, self.sch, js8_count.Counts(self.out + '/counts.json', *self.js8), now=lambda: self.t)
        self.r.POLL, self.r.RETRY, self.r.SETTLE, self.r.FINISH_FOR, self.code = 0.05, 0.2, 0.4, 6, None
        self.r.OWN, say, self.lines = 0.3, self.r.say, getattr(self, 'lines', [])
        self.r.say = lambda text, file=None: (self.lines.append(text), say(text, file))[1]
        return self.r

    @property
    def said(self):
        """what the runs printed"""
        return '\n'.join(self.lines)

    def go(self):
        self.th = threading.Thread(target=lambda: setattr(self, 'code', self.r.run()), daemon=True)
        self.th.start()

    def listening(self, want=None):
        until(lambda: self.r.tuned and (want is None or self.r.cur == want))

    def ended(self):
        self.th.join(20)
        assert not self.th.is_alive()
        return self.code

    def stop(self):
        open(self.out + '/STOP', 'w').close()
        return self.ended()

    def counts(self):
        with open(self.out + '/counts.json') as f:
            return json.load(f)

    def sent(self, m):
        return [p for t, p in self.radio.got if t == m]


def until(ok, secs=10):
    end = time.monotonic() + secs
    while not ok():
        assert time.monotonic() < end, 'not in %d s' % secs
        time.sleep(0.01)


@pytest.fixture
def rig(tmp_path, js8):
    made = []

    def make(**kw):
        made.append(Rig(tmp_path, js8, **kw))
        return made[-1]
    yield make
    for x in made:
        x.r.killed = x.radio.end = True


def last(g):
    """the last line of the log, which is the ending's: without its time"""
    line = open(g.out + '/hourly.txt').read().splitlines()[-1][20:]
    assert line.startswith('ended: ') and 'TX lock' in line and 'To do: ' in line and line.endswith('.'), line
    with open(g.out + '/status.json') as f:
        assert json.load(f)['text'] == line
    return line


def as_found(g, lock=0):
    r = g.radio
    assert (r.st['rx_hz'], r.st['mode'], r.rows[listen.DECODING], r.rows[listen.TX_LOCK]) == (HOME['rx_hz'], HOME['mode'], 1, lock)
    assert not os.path.exists(g.out + '/found.json')


def never_keys(g):
    for m, p in g.radio.got:
        listen.guard(m, p, unlock=True)
        assert m not in (T.KEY, T.TEXT_SEND, T.FT8_SEND, T.SSTV_SEND, T.PACKET, T.SET_STEP)


# --- the words --------------------------------------------------------------------------------------------------------
def test_frames_read_as_js8call_sent_them(js8):
    """JS8Call's own frames for each line of the corpus, joined and read, give the line back."""
    words, huff, _ = js8
    lines = open(DATA + '/js8_corpus.txt').read().splitlines()
    rows = open(DATA + '/js8_corpus_full.txt').read().splitlines()
    assert len(lines) == len(rows) == 332
    done = 0
    for line, row in zip(lines, rows):
        j, frames = js8_count.Joiner(), [f.split(':') for f in row.split('\t')[2:]]
        for i, (bits, chars) in enumerate(frames):
            j.add(dict(sub=0, slot=i, lines=[dict(hz=900 + i, bits=int(bits), text=chars, snr=0)]))
        want = line.upper()
        got = js8_count.pieces(j.take(dict(sub=0, slot=0, hz=900)) or [], dict(text=want, flags=0), words, huff)
        done += got is not None and ''.join(t for t, _ in got).rstrip() == want.rstrip()
    assert done == 332


def frames_of(line):
    """the corpus's frames for a line that starts so: [(12 characters, bits)], and the line"""
    lines = open(DATA + '/js8_corpus.txt').read().splitlines()
    n = next(i for i, x in enumerate(lines) if x.startswith(line))
    row = open(DATA + '/js8_corpus_full.txt').read().splitlines()[n]
    return [(c, int(b)) for b, c in (f.split(':') for f in row.split('\t')[2:])], lines[n].upper()


def test_sorting(js8):
    s = js8_count.Sorter(js8[0])

    def go(text):
        return ' '.join('<%s>%s' % (k, t or '') if k != 'word' else t for k, t, _ in s.sort([(w, False) for w in text.split()]))
    assert go('KN4CRD VE1ABC/P 4X1AB W1AW DE K1XYZ: 3DA0RS') == '<callsign> <callsign> <callsign> <callsign> DE <callsign> <callsign>'
    assert go('GRID FN84 FN84AB RR73 73') == 'GRID <grid> <grid> RR73 <number>'
    assert go('GOOD MORNING DAVE, COPY YOU') == 'GOOD MORNING DAVE COPY YOU'
    assert go('VE1ABC SOLAR PANEL WORKING') == '<callsign> SOLAR PANEL WORKING'
    assert go('VE1ABC BOB IS IN THE ANTENNA') == '<callsign> BOB IS IN THE ANTENNA'
    assert go('KILO NOVEMBER 4 CHARLIE ROMEO DELTA') == ' '.join(['<spelled>'] * 6)
    assert go('K N 4 C R D') == ' '.join(['<spelled>'] * 6)
    assert go('KN4... BOB') == '<cut> BOB'
    assert go('AT BOB@GMAIL.COM 5551234 IC7300 100MW') == 'AT <not_in_list>BOB@GMAIL.COM <number> <mixed> 100MW'
    assert go('@SOMEGRP @ALLCALL') == '<group> @ALLCALL'


# --- the schedule -----------------------------------------------------------------------------------------------------
def test_schedule():
    s = listen.Schedule('Mon,Thu 2330-0100 3.578 slow # a net\n0000-2400 7.078 normal,fast\n', 15)
    at = [(MON0, 7078000, 0), (MON0 + 900, 7078000, 1), (MON0 + 23.5 * 3600, 3578000, 3), (MON0 + 24.9 * 3600, 3578000, 3),
          (MON0 + 25 * 3600, 7078000, 0), (MON0 + 47.6 * 3600, 7078000, 0)]
    assert [s.at(t) for t, _, _ in at] == [(hz, sub) for _, hz, sub in at]
    for bad in ('0000-2300 7.078 normal', '0000-2400 7.078 quick', '0000-2460 7.078 normal', 'Foo 0000-2400 7.078 normal', '7.078'):
        with pytest.raises(SystemExit):
            listen.Schedule(bad + '\n')
    listen.Schedule(open(os.path.join(HERE, 'listen-schedule.txt')).read())
    net = listen.Schedule('Mon 0055-0235 7.107 normal,slow\n0000-2400 7.078 normal,slow\n')      # a net opens in its first submode
    assert [net.at(MON0 + 60 * m)[1] for m in (0, 54, 55, 114, 115, 154, 155, 180)] == [0, 0, 0, 0, 3, 3, 0, 3]


# --- the link ---------------------------------------------------------------------------------------------------------
def test_schedule_change_and_clean_stop(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.go()
    g.listening((7078000, 0))
    assert g.radio.rows[listen.TX_LOCK] == 1 and g.radio.st['mode'] == 1
    g.t = MON0 + 3600
    g.listening((14078000, 1))
    assert (g.radio.st['rx_hz'], g.radio.rows[listen.DECODING]) == (14078000, 4)
    assert g.stop() == 0
    as_found(g)
    assert not os.path.exists(g.out + '/STOP')
    # TX lock went on before the first dial change, and off after the last
    seq = [('lock', p[2]) if m == T.SET_VALUE and p[:2] == b'\xa9\x40' else ('dial', 0) for m, p in g.radio.got
           if m == T.STATE_SET or m == T.SET_VALUE and p[:2] == b'\xa9\x40']
    assert seq[0] == ('lock', 1) and seq[-1] == ('lock', 0) and seq.count(('lock', 0)) == 1
    never_keys(g)


def test_a_radio_that_lists_the_decoder_row(rig):
    """one from before decoders-mode"""
    g = rig()
    g.radio.no_decoder_row = False
    g.go()
    g.listening()
    assert g.stop() == 0
    as_found(g)


@pytest.mark.parametrize('drop', [False, True])
def test_a_radio_that_does_not_list_the_decoder_row(rig, drop):
    g = rig()
    g.radio.no_decoder_row, g.r.CHECK = True, 0.2
    asked = lambda: sum(oproto.decode_payload(T.SET_GET, p)['item'] == listen.DECODING for p in g.sent(T.SET_GET))
    g.go()
    g.listening()
    until(lambda: g.r.left)
    if drop:
        g.radio.drop()
        until(lambda: g.radio.opens == 2)
    n = asked()
    until(lambda: asked() > n + 2 or g.code is not None)     # each minute's look, a few times over
    assert g.radio.opens == 1 + drop
    assert g.stop() == 0


def test_lock_found_on_stays_on(rig):
    g = rig()
    g.radio.rows[listen.TX_LOCK] = 1
    g.go()
    g.listening()
    assert g.stop() == 0
    as_found(g, lock=1)


def test_lost_link_comes_back(rig):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(g.radio.drop)
    until(lambda: g.radio.opens == 2 and g.r.tuned and g.radio.up)
    assert g.radio.rows[listen.TX_LOCK] == 1 and g.r.drops == 1
    assert g.stop() == 0
    as_found(g)                             # as before the first session, not as the second found it


def test_silent_radio_is_a_lost_link(rig):
    g = rig()
    g.r.SILENT = 0.3
    g.go()
    g.listening()
    g.radio.answers = g.radio.up = False
    until(lambda: g.r.drops == 1)
    g.radio.answers = True
    g.r.tuned = None
    g.listening()
    assert g.stop() == 0
    as_found(g)


def test_link_gone_for_good_then_restore(rig):
    g = rig(lost_hours=0.0002)
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.drop(back=False))
    until(lambda: g.r.drops == 1)
    os.unlink(g.a.port)
    assert g.ended() == 4
    assert os.path.exists(g.out + '/found.json') and g.radio.rows[listen.TX_LOCK] == 1
    assert 'NOT AS FOUND' in open(g.out + '/hourly.txt').read()
    g.radio.later(g.radio.plug)
    until(lambda: os.path.exists(g.a.port))
    g.new(restore=True)
    g.go()
    assert g.ended() == 0
    as_found(g)


def lock_never_lifted(g):
    """no later run, its clean end or --restore turns TX lock off after a doubt"""
    r, n = g.radio, len(g.radio.got)
    r.st['flags'] = 0
    for i in listen.OFF_ROWS:
        r.rows[i] = 0
    g.new(restore=True)
    g.go()
    g.ended()
    assert r.rows[listen.TX_LOCK] == 1
    g.new()
    g.go()
    g.listening()
    assert g.stop() == 0 and r.rows[listen.TX_LOCK] == 1
    assert LOCK_OFF not in [p for m, p in r.got[n:] if m == T.SET_VALUE]


LOCK_OFF = oproto.encode_payload(T.SET_VALUE, dict(item=listen.TX_LOCK, value=0))
KEYUPS = {'state': lambda r: (r.st.update(flags=1), r.state()), 'tx_state': lambda r: r.raw(listen.TX_STATE, bytes(24)),
          'ptt': lambda r: r.push(T.PTT_STATE, on=1, reason=0, txcheck=0), 'js8': lambda r: r.js8tx(run=1)}


@pytest.mark.parametrize('how', KEYUPS)
def test_key_up_stops_the_run(rig, how):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(lambda: KEYUPS[how](g.radio))
    assert g.ended() == 3
    assert b'\0' in g.sent(T.PTT) and b'\0\0\0' in g.sent(T.JS8_SEND)
    assert g.radio.rows[listen.TX_LOCK] == 1 and g.radio.st['rx_hz'] == HOME['rx_hz']
    assert 'TX lock is left on' in open(g.out + '/hourly.txt').read()
    lock_never_lifted(g)
    never_keys(g)


@pytest.mark.parametrize('how', ['error', 'reads back off'])
def test_tx_lock_refused(rig, how):
    g = rig()
    g.radio.lock_error, g.radio.lock_works = how == 'error', how == 'error'
    g.go()
    assert g.ended() == 2
    assert g.r.tried is False and g.radio.st['rx_hz'] == HOME['rx_hz'] and g.r.cur is None
    assert 'TX lock' in open(g.out + '/hourly.txt').read()


@pytest.mark.parametrize('row', list(listen.OFF_ROWS) + ['auto', 'gone'])
def test_anything_that_may_key_refuses(rig, row):
    g = rig()
    if row == 'auto':
        g.radio.auto = 1
    elif row == 'gone':
        del g.radio.rows[listen.VOX]
    else:
        g.radio.rows[row] = 1
    g.go()
    assert g.ended() == 2
    assert not g.sent(T.STATE_SET) and not g.sent(T.SET_VALUE)      # nothing was changed


def test_auto_reply_an_old_radio_does_not_show_is_turned_off(rig):
    g = rig()
    g.radio.auto, g.radio.auto_shown = 0x7F, False
    g.go()
    g.listening()
    assert g.radio.auto == 0
    g.stop()


def test_dial_turned_at_the_radio_is_left_there(rig):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(lambda: (g.radio.st.update(rx_hz=7200000), g.radio.state()))
    assert g.ended() == 2
    assert g.radio.st['rx_hz'] == 7200000 and g.radio.rows[listen.TX_LOCK] == 0


def test_tx_lock_turned_off_at_the_radio_ends_it(rig):
    g = rig()
    g.go()
    g.listening()
    g.radio.rows[listen.TX_LOCK] = 0
    assert g.ended() == 2


def test_dial_the_radio_refuses_shows_at_the_start(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 144.178 normal\n')
    g.go()
    assert g.ended() == 2 and g.r.cur is None
    as_found(g)


@pytest.mark.parametrize('what', ['volts', 'temp'])
def test_supply_and_pa_limits(rig, what):
    g = rig()
    g.r.LOW_FOR = 0.3
    g.go()
    g.listening()
    setattr(g.radio, what, dict(volts=11000, temp=510)[what])
    assert g.ended() == 5
    as_found(g)


def test_hourly_and_daily_lines(rig):
    g = rig()
    g.r.HOUR = 0.3
    g.go()
    g.listening()
    until(lambda: open(g.out + '/hourly.txt').read().count('NOTHING DECODED') >= 2 if os.path.exists(g.out + '/hourly.txt') else False)
    g.t = MON0 + 86400
    until(lambda: os.path.exists(g.out + '/daily.txt'))
    g.radio.rows[listen.VOX] = 1            # turned on at the radio: the hourly check sees it
    assert g.ended() == 2
    as_found(g, lock=1)
    assert re.search(r'supply 13\.8-13\.8 V, PA 25 C at most, 0 frames', open(g.out + '/hourly.txt').read())
    assert '2026-12-21: ' in open(g.out + '/daily.txt').read()


# --- review-360 -------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize('ends', [False, True])
def test_h1_found_transmitting_after_a_lost_link(rig, ends):
    """an unkey at once, and TX lock stays on, also when the key-up ends just as it is seen"""
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        old(m, seq, f)
        if ends and m == T.STATE_GET and r.opens > 1:
            r.st['flags'] = 0
    r.answer = answer
    r.later(lambda: (r.st.update(flags=1), r.drop()))
    until(lambda: r.opens == 2)
    n = len(r.got)
    assert g.ended() == 3
    after = [m for m, _ in r.got[n:]]
    assert T.PTT in after and T.CONTROL not in after[:after.index(T.PTT)] and T.SET_VALUE not in after[:after.index(T.PTT)]
    assert not r.st['flags'] & 1 and r.rows[listen.TX_LOCK] == 1 and r.st['rx_hz'] == HOME['rx_hz']
    r.answer = old
    lock_never_lifted(g)


def test_h1_found_transmitting_at_the_start(rig):
    g = rig()
    g.radio.st['flags'] = 1
    g.go()
    assert g.ended() == 3
    assert g.sent(T.PTT) and not g.radio.st['flags'] & 1
    assert not g.sent(T.STATE_SET) and not g.sent(T.SET_VALUE)      # nothing else was changed
    assert 'as found' not in open(g.out + '/hourly.txt').read()


def test_h1_keyed_while_being_put_back(rig):
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.STATE_SET:
            r.st['flags'], r.answer = 1, old
        old(m, seq, f)
    r.answer = answer
    assert g.stop() == 3
    assert g.sent(T.PTT) and not r.st['flags'] & 1 and r.rows[listen.TX_LOCK] == 1
    lock_never_lifted(g)


def test_h1_the_link_drops_with_the_key_up(rig):
    """USB goes as it keys, before the unkey could be sent: it goes back for it"""
    g = rig()
    g.go()
    g.listening()
    r = g.radio
    r.unkeys = False
    r.later(lambda: (r.st.update(flags=1), r.state()))
    until(lambda: g.sent(T.PTT))
    r.later(lambda: (setattr(r, 'unkeys', True), r.drop()))
    assert g.ended() == 3
    assert r.opens == 2 and not r.st['flags'] & 1 and r.rows[listen.TX_LOCK] == 1
    lock_never_lifted(g)


def test_h1_a_start_refused_puts_nothing_back(rig):
    """an old found.json, and VOX on since: TX lock isn't touched, and --restore leaves it on too while VOX is on"""
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=0), open(g.out + '/found.json', 'w'))
    g.radio.rows.update({listen.TX_LOCK: 1, listen.VOX: 1})
    g.new()
    g.go()
    assert g.ended() == 2
    assert not g.sent(T.STATE_SET) and not g.sent(T.SET_VALUE) and os.path.exists(g.out + '/found.json')
    g.new(restore=True)
    g.go()
    g.ended()
    assert g.radio.rows[listen.TX_LOCK] == 1 and 'VOX is on' in open(g.out + '/hourly.txt').read()


def test_a_fault_here_leaves_tx_lock_on(rig):
    g = rig()
    g.go()
    g.listening()
    g.r.limits = lambda: 1 / 0
    assert g.ended() == 1
    as_found(g, lock=1)


def test_m1_a_closed_session_is_opened_again(rig):
    g = rig()
    g.go()
    g.listening()
    n = len(g.sent(T.HELLO))
    g.radio.later(g.radio.close_session)
    until(lambda: len(g.sent(T.HELLO)) > n and g.r.tuned and g.radio.up, 5)
    assert g.r.drops == 1 and g.radio.rows[listen.TX_LOCK] == 1
    assert g.stop() == 0
    as_found(g)


def test_m1_a_closed_session_at_the_stop(rig):
    """the PC slept, then STOP: the session is opened again to put the radio back"""
    g = rig()
    g.r.POLL = 60
    g.go()
    g.listening()
    g.radio.close_session()
    assert g.stop() == 0
    as_found(g)


@pytest.mark.parametrize('what', ['dial', 'mode', 'lock', 'decoder', 'filter', 'vox'])
def test_m2_a_person_used_the_radio_while_the_link_was_down(rig, what):
    g = rig()
    g.go()
    g.listening()
    until(lambda: g.r.left)
    r = g.radio

    def person():
        {'dial': lambda: r.st.update(rx_hz=14250000, tx_hz=14250000), 'mode': lambda: r.st.update(mode=0),
         'lock': lambda: r.rows.update({listen.TX_LOCK: 0}), 'decoder': lambda: r.rows.update({listen.DECODING: 1}),
         'filter': lambda: r.st.update(filter_hz=500), 'vox': lambda: r.rows.update({listen.VOX: 1})}[what]()
        r.drop()
    r.later(person)
    until(lambda: r.opens == 2)
    n, st, rows = len(r.got), dict(r.st), dict(r.rows)
    assert g.ended() == 2
    assert (r.st, r.rows) == (st, rows)
    assert not [m for m, _ in r.got[n:] if m in (T.STATE_SET, T.SET_VALUE, T.JS8_CTL, T.FT8_CLOCK)]
    assert ('VOX is on' if what == 'vox' else 'changed at the radio') in open(g.out + '/hourly.txt').read()


def test_m2_a_drop_in_the_middle_of_a_tune_is_no_person(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.go()
    g.listening((7078000, 0))
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.JS8_CTL:                  # the dial went, the decoder didn't
            r.answer = old
            r.drop()
        else:
            old(m, seq, f)
    r.answer = answer
    g.t = MON0 + 3600
    g.listening((14078000, 1))
    assert g.r.drops == 1 and g.stop() == 0
    as_found(g)


def test_a_radio_used_since_a_crash_is_found_anew(rig):
    """a crash, then somebody used the radio: the next run puts back what it finds then, not the old dial"""
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=0, last=dict(rx_hz=[7078000], mode=[1], decoding=[3])), open(g.out + '/found.json', 'w'))
    g.radio.st.update(rx_hz=5000000, tx_hz=5000000)
    g.new()
    g.go()
    g.listening()
    assert g.stop() == 0
    assert g.radio.st['rx_hz'] == 5000000 and g.radio.rows[listen.TX_LOCK] == 0


@pytest.mark.parametrize('row', list(listen.OFF_ROWS) + ['auto'])
def test_m3_switched_on_during_a_run(rig, row):
    g = rig()
    g.go()
    g.listening()
    r = g.radio
    r.later((lambda: (setattr(r, 'auto', 1), r.js8tx())) if row == 'auto' else lambda: r.switch(row))
    assert g.ended() == 2
    as_found(g, lock=1)
    said = open(g.out + '/hourly.txt').read()
    assert 'TX lock is left on' in said and ("JS8's automatic replies" if row == 'auto' else listen.OFF_ROWS[row]) in said
    r.auto = 0
    lock_never_lifted(g)


def test_m3_vox_switched_on_without_a_push(rig):
    g = rig()
    g.r.CHECK = 0.2
    g.go()
    g.listening()
    g.radio.rows[listen.VOX] = 1
    assert g.ended() == 2
    as_found(g, lock=1)


def test_m6_a_turn_waits_for_a_message(rig):
    g = rig(schedule='0000-2400 7.078 turbo,normal\n')
    g.r.GAP = 1000
    g.go()
    g.listening((7078000, 2))
    frames, text = frames_of('Signal report 559')
    r, one = g.radio, lambda i, f: dict(slot=100 + i, sub=2, flags=1, lines=[dict(snr=-7, dt_cs=0, hz=1000, bits=f[1], text=f[0])])
    r.later(lambda: r.push(T.JS8_LIST, **one(0, frames[0])))
    until(lambda: g.r.counts.total.get('frames'))
    g.t = MON0 + 900                        # the next turn
    time.sleep(0.5)
    assert g.r.cur == (7078000, 2)
    r.later(lambda: [r.push(T.JS8_LIST, **one(i, f)) for i, f in enumerate(frames) if i])
    g.listening((7078000, 0))
    assert g.r.counts.total['frames'] == len(frames)
    assert g.stop() == 0


def test_m6_a_schedule_line_waits_a_while_only(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 normal\n')
    g.r.GAP, g.r.LINE_HOLD = 1000, 0.5
    g.go()
    g.listening((7078000, 0))
    chars, bits = frames_of('Signal report 559')[0][0]
    g.radio.later(lambda: g.radio.push(T.JS8_LIST, slot=1, sub=0, flags=1, lines=[dict(snr=-7, dt_cs=0, hz=1000, bits=bits, text=chars)]))
    until(lambda: g.r.counts.total.get('frames'))
    g.t = MON0 + 3600
    g.listening((14078000, 0))
    assert g.stop() == 0 and g.r.counts.total['messages_cut_by_the_schedule'] == 1


def test_l1_an_old_found_and_a_radio_without_js8(rig):
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=0), open(g.out + '/found.json', 'w'))
    g.radio.caps = 3
    g.new()
    g.go()
    assert g.ended() == 2 and os.path.exists(g.out + '/found.json')


def test_l2_a_full_disk_at_a_lost_link(rig, monkeypatch):
    g = rig()
    g.go()
    g.listening()

    def full(*_):
        raise OSError(28, 'No space left on device')
    monkeypatch.setattr(g.r.counts, 'save', full)
    g.radio.later(g.radio.drop)
    until(lambda: g.radio.opens == 2 and g.r.tuned and g.radio.up)
    assert g.stop() == 0
    as_found(g)


# --- review-360-2 -----------------------------------------------------------------------------------------------------
@pytest.mark.parametrize('times', [2, 4])
def test_r2_m1_keyed_again_and_again_while_being_put_back(rig, times):
    """each key-up seen is unkeyed, not only the first"""
    g = rig()
    g.go()
    g.listening()
    r, old, n = g.radio, g.radio.answer, [0]

    def answer(m, seq, f):
        if m in (T.STATE_SET, T.FT8_CLOCK, T.JS8_CTL) and n[0] < times:
            n[0] += 1
            r.st['flags'] = 1
        old(m, seq, f)
    r.answer = answer
    assert g.stop() == 3
    assert n[0] == times and not r.st['flags'] & 1 and len(g.sent(T.PTT)) >= times
    as_found(g, lock=1)
    assert 'TX lock is left on' in last(g) and 'turn TX lock off there' in last(g)
    r.answer = old
    lock_never_lifted(g)


def test_r2_the_radios_own_ptt_can_not_be_ended_from_here(rig):
    """opctl.c: PTT off ends only the link's own key-up; it says so, and TX lock on is refused while it transmits"""
    g = rig()
    g.r.UNKEY_FOR = g.r.FINISH_FOR = 0.5
    g.go()
    g.listening()
    r = g.radio
    r.unkeys = False
    r.later(lambda: r.st.update(flags=1))
    assert g.ended() == 3 and r.st['flags'] & 1
    assert 'STILL TRANSMITTING' in last(g) and 'let go of PTT' in last(g) and 'as found.' not in last(g)
    lock_never_lifted(g)


@pytest.mark.parametrize('used', ['dial', 'decoder', 'dial, half put back'])
def test_r2_m2_the_crashed_runs_tx_lock_is_not_the_owners(rig, used):
    """killed with TX lock on, then somebody used the radio: TX lock goes back as the first run found it"""
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=0, last=dict(rx_hz=[7078000], mode=[1], decoding=[3])), open(g.out + '/found.json', 'w'))
    g.radio.rows.update({listen.TX_LOCK: 1, listen.DECODING: 2 if used == 'decoder' else 3})
    g.radio.st.update(mode=1, **dict.fromkeys(('rx_hz', 'tx_hz'), 7078000 if used == 'decoder' else 5000000))
    g.new()
    g.go()
    g.listening()
    assert g.stop() == 0
    assert g.radio.rows[listen.TX_LOCK] == 0 and g.radio.st['rx_hz'] == (7078000 if used == 'decoder' else 5000000)
    assert 'TX lock is off. To do: nothing.' in last(g)


def test_r2_m2_a_doubt_outlives_a_crash_and_a_used_radio(rig):
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=1, lock_why='VOX is on', last=dict(rx_hz=[7078000], mode=[1], decoding=[3])), open(g.out + '/found.json', 'w'))
    g.radio.rows[listen.TX_LOCK] = 1
    g.new()
    g.go()
    g.listening()
    assert g.stop() == 4 and g.radio.rows[listen.TX_LOCK] == 1
    assert 'TX lock is left on (VOX is on)' in last(g)


def test_r2_m2_the_end_names_a_tx_lock_that_is_on(rig):
    g = rig()
    g.radio.rows[listen.TX_LOCK] = 1
    g.go()
    g.listening()
    assert g.stop() == 0
    assert 'TX lock is on. To do: nothing; to transmit, turn TX lock off at the radio.' in last(g)
    g.new(restore=True)
    g.go()
    assert g.ended() == 0 and 'TX lock is on.' in last(g) and 'no earlier run' in last(g)


@pytest.mark.parametrize('how', ['drop', 'close_session'])
@pytest.mark.parametrize('n', range(1, 14))
def test_r2_m3_a_link_drop_in_the_put_back_is_no_person(rig, how, n):
    g = rig()
    g.go()
    g.listening()
    until(lambda: g.r.left)
    r, old, seen = g.radio, g.radio.answer, []

    def answer(m, seq, f):
        if g.r.ending and T.SUBSCRIBE not in seen:
            seen.append(m)
            if len(seen) == n:
                old(m, seq, f)              # done, but the answer may be lost
                getattr(r, how)()
                return
        old(m, seq, f)
    r.answer = answer
    assert g.stop() == 0
    as_found(g)                             # "was": the drop came after TX lock went back, with nothing left to do
    assert re.search('TX lock (is off|was off when last read). To do: nothing.', last(g))


def test_r2_m4_a_full_disk_at_a_turn_ends_nothing(rig, monkeypatch):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.go()
    g.listening((7078000, 0))
    real = os.fsync

    def full(*_):
        raise OSError(28, 'No space left on device')
    monkeypatch.setattr(listen.os, 'fsync', full)
    g.t = MON0 + 3600
    g.listening((14078000, 1))
    time.sleep(0.2)
    assert g.th.is_alive() and not os.path.exists(g.out + '/found.json.new')
    assert g.stop() == 0                    # still full
    as_found(g)
    monkeypatch.setattr(listen.os, 'fsync', real)


def test_r2_m4_full_disk_and_a_key_up_never_name_restore(rig, monkeypatch):
    """found.json still says TX lock off, so --restore would turn it off after a key-up"""
    g = rig(lost_hours=0.0001)
    g.r.UNKEY_FOR = g.r.FINISH_FOR = 0.5
    g.go()
    g.listening()

    def full(*_):
        raise OSError(28, 'No space left on device')
    monkeypatch.setattr(listen.os, 'fsync', full)
    g.radio.unkeys = False
    g.radio.later(lambda: g.radio.st.update(flags=1))
    assert g.ended() == 3
    assert "don't run --restore" in last(g)


def test_r2_m5_the_last_line_when_the_link_is_down(rig):
    g = rig(lost_hours=0.0001)
    g.r.FINISH_FOR = 0.5
    g.go()
    g.listening()
    g.radio.later(lambda: (g.radio.drop(back=False), os.unlink(g.a.port)))
    assert g.ended() == 4
    assert 'The radio does not answer. TX lock was on when last read.' in last(g) and 'plugged in, then run --restore' in last(g)


def test_r2_m5_the_last_line_when_the_radio_never_answered(rig):
    g = rig()
    g.radio.answers = False
    os.unlink(g.a.port)
    g.go()
    assert g.ended() == 4
    assert 'Nothing was changed. The radio does not answer. TX lock was not read. To do: see that the radio is on' in last(g)


def test_r2_m5_the_last_line_when_tx_begins_after_the_end(rig):
    """TX lock went back, then somebody keyed: theirs, and named"""
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.SET_GET and f['item'] == listen.TX_LOCK and LOCK_OFF in g.sent(T.SET_VALUE):
            r.answer = old
            r.st['flags'] = 1
            r.state()
        old(m, seq, f)
    r.answer = answer
    assert g.stop() == 0
    assert 'began to transmit just as' in last(g) and 'TX lock is off.' in last(g)


def test_r2_l1_a_dial_turned_during_the_setup(rig):
    """between the look and the first tune: it is left there, and TX lock goes back"""
    g = rig()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.SET_VALUE and r.answer is not old:
            r.answer = old
            r.st.update(rx_hz=5000000, tx_hz=5000000)
        old(m, seq, f)
    r.answer = answer
    g.go()
    assert g.ended() == 2
    assert r.st['rx_hz'] == 5000000 and not g.sent(T.STATE_SET) and r.rows[listen.TX_LOCK] == 0
    assert 'as they were left at the radio. TX lock is off.' in last(g)


def test_r2_l1_a_dial_turned_during_the_put_back(rig):
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if g.r.ending and m == T.JS8_CTL:
            r.answer = old
            r.st.update(rx_hz=5000000, tx_hz=5000000)
        old(m, seq, f)
    r.answer = answer
    assert g.stop() == 2
    assert r.st['rx_hz'] == 5000000 and r.rows[listen.TX_LOCK] == 0


def test_r2_l2_stop_while_the_radio_asks_for_control(rig):
    g = rig()
    g.radio.usb_control = 'ask'
    g.go()
    until(lambda: g.radio.access == 1)
    t = time.monotonic()
    assert g.stop() == 0
    assert time.monotonic() - t < 4 and not os.path.exists(g.out + '/STOP') and not g.sent(T.SET_VALUE)
    assert 'Nothing was changed. TX lock is off.' in last(g)


def test_r2_l2_stop_while_the_link_is_down_goes_back_for_it(rig):
    g = rig()
    g.r.RETRY = 1
    g.go()
    g.listening()
    r = g.radio
    r.later(lambda: r.drop(back=False))
    until(lambda: g.r.drops == 1 and not g.r.s)
    open(g.out + '/STOP', 'w').close()
    until(lambda: g.r.ending)
    r.later(r.plug)
    assert g.ended() == 0
    as_found(g)


def test_r2_l3_tx_lock_on_that_state_does_not_show_goes_off_again(rig):
    g = rig()
    r = g.radio
    r.state = lambda seq=0: r.push(T.STATE, seq, **r.st) or setattr(r, 'pushed', r.now())
    g.go()
    assert g.ended() == 2
    assert r.rows[listen.TX_LOCK] == 0 and 'nothing was touched' not in last(g) and 'TX lock is off.' in last(g)
    assert not os.path.exists(g.out + '/found.json')


@pytest.mark.parametrize('text', ['{"words": ', '[3]', '{"today": 3}'])
def test_r2_l4_an_unreadable_counts_file(rig, text):
    """--restore needs none; a run puts it aside and counts anew"""
    g = rig()
    json.dump(dict(HOME, decoding=1, tx_lock=0), open(g.out + '/found.json', 'w'))
    g.radio.rows[listen.TX_LOCK] = 1
    with open(g.out + '/counts.json', 'w') as f:
        f.write(text)
    assert listen.main(['--port', g.a.port, '--out', g.out, '--restore']) == 0 if threading.current_thread() is threading.main_thread() else True
    as_found(g)
    assert open(g.out + '/counts.json').read() == text
    counts, note = listen.open_counts(g.out + '/counts.json', g.js8)
    assert 'unreadable-1' in note and not counts.d['words'] and open(g.out + '/counts.json.unreadable-1').read() == text


def test_r2_l5_a_damaged_day_leaves_the_others_packed(tmp_path):
    d = str(tmp_path)
    for day in ('2026-12-01', '2026-12-02'):
        with open(d + '/messages-%s.jsonl' % day, 'w') as f:
            f.write('{"a": 1}\n')
    whole = bytearray(gzip.compress(b'{"a": 1}\n' * 50))
    whole[10] = 0xFF                        # no deflate block type: zlib's own error
    with open(d + '/messages-2026-12-01.jsonl.gz', 'wb') as f:
        f.write(whole)
    k = js8_keep.Keeper(d, 0, print)
    k.add('2026-12-22', {'a': 2})
    k.close()
    assert os.path.exists(d + '/messages-2026-12-01.jsonl') and os.path.exists(d + '/messages-2026-12-02.jsonl.gz')


# --- as the firmware answers ------------------------------------------------------------------------------------------
@pytest.mark.parametrize('mode', [0, 2, 4, 8, 7])
def test_fw_the_decoder_goes_back_without_its_row(rig, mode):
    """found from FT8_STATE and put back with FT8_CTL or JS8_CTL; WSPR has no message, and it says so"""
    g = rig()
    g.radio.rows[listen.DECODING] = mode
    g.go()
    g.listening()
    assert g.stop() == 0
    assert g.radio.rows[listen.DECODING] == (mode if mode != 7 else 0) and g.radio.rows[listen.TX_LOCK] == 0
    assert ('pick it at the radio' in last(g)) == (mode == 7)


def test_fw_a_decoder_changed_with_the_link_down_is_seen_without_its_row(rig):
    g = rig()
    g.go()
    g.listening()
    until(lambda: g.r.left)
    g.radio.later(lambda: (g.radio.rows.update({listen.DECODING: 1}), g.radio.drop()))
    assert g.ended() == 2 and g.radio.rows[listen.DECODING] == 1
    assert 'the decoder was changed at the radio' in last(g) and 'TX lock is on.' in last(g) and 'turn TX lock off at the radio' in last(g)


ASKS = {'vox': listen.VOX, 'lock row': listen.TX_LOCK, 'clock': T.FT8_CLOCK, 'dial': T.STATE_SET, 'js8': T.JS8_CTL}


@pytest.mark.parametrize('what', ASKS)
def test_fw_a_plain_error_is_no_lost_link(rig, what):
    """one request refused, whichever: the session stays open, and it goes on"""
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.r.CHECK = 0.2
    g.go()
    g.listening((7078000, 0))
    g.radio.refuse[ASKS[what]] = 7
    g.t = MON0 + 3600
    time.sleep(0.5)
    g.radio.refuse.clear()
    g.listening((14078000, 1))
    assert g.r.drops == 0 and g.radio.opens == 1 and len(g.sent(T.HELLO)) == 1
    assert g.stop() == 0
    as_found(g)


def test_fw_a_dial_always_refused_ends_it(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.r.CHECK, g.r.FINISH_FOR = 0.05, 0.5
    g.go()
    g.listening((7078000, 0))
    g.radio.refuse[T.JS8_CTL] = 7
    g.t = MON0 + 3600
    until(lambda: g.r.ending)
    g.radio.refuse.clear()
    assert g.ended() == 2 and 'refused the next turn five times' in last(g)
    as_found(g)


@pytest.mark.parametrize('how', ['busy', 'refuse'])
def test_fw_no_control_at_the_start(rig, how):
    """ERROR 7: the other link has it; or somebody at the radio said no"""
    g = rig()
    g.radio.usb_control = how
    g.go()
    assert g.ended() == 2 and len(g.sent(T.HELLO)) == 1
    assert 'gave no control' in last(g) and 'Nothing was changed. TX lock is off. To do: nothing.' in last(g)


def test_fw_control_taken_back(rig):
    g = rig()
    g.go()
    g.listening()
    r = g.radio
    r.later(lambda: (setattr(r, 'usb_control', 'refuse'), r.set_access(0, 6)))
    assert g.ended() == 2
    assert 'control was taken back' in last(g) and 'TX lock is on.' in last(g) and 'run --restore' in last(g)
    r.usb_control = 'allow'
    g.new(restore=True)
    g.go()
    assert g.ended() == 0
    as_found(g)


# --- fix-360-3 ---------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize('home', [(3700000, 0, 0), (3700000, 0, 1), (7100000, 1, 0), (7074000, 1, 1), (14250000, 1, 0), (14074000, 1, 2), (14250000, 2, 0)])
@pytest.mark.parametrize('dials', [(7078000,), (14078000, 7078000), (7078000, 14078000)])
def test_f3_m1_the_radios_own_sideband_change_is_no_person(rig, home, dials):
    """stopping JS8 gives voice its own side back, LSB under 10 MHz: the end still puts back all that was found"""
    g = rig(schedule='0000-0100 %.3f normal\n0000-2400 %.3f fast\n' % (dials[0] / 1e6, dials[-1] / 1e6))
    r = g.radio
    r.st.update(rx_hz=home[0], tx_hz=home[0], mode=home[1])
    r.rows[listen.DECODING] = home[2]
    g.go()
    g.listening((dials[0], 0))
    if len(dials) > 1:
        g.t = MON0 + 3600
        g.listening((dials[1], 1))
    assert r.st['mode'] == 1 and g.stop() == 0
    assert 'The radio is as found. ' in last(g) and 'TX lock is off. To do: nothing.' in last(g)
    assert (r.st['rx_hz'], r.st['mode'], r.rows[listen.DECODING], r.rows[listen.TX_LOCK]) == (*home, 0) and not os.path.exists(g.out + '/found.json')


def test_f3_m1_a_pick_of_lsb_for_js8_is_no_person_and_stays(rig):
    g = rig(schedule='0000-0100 7.078 normal\n0000-2400 14.078 fast\n')
    g.radio.picks['js8'] = 0
    g.go()
    g.listening((7078000, 0))
    assert g.radio.st['mode'] == 1          # where JS8 is heard
    g.t = MON0 + 3600
    g.listening((14078000, 1))
    assert g.stop() == 0 and g.radio.picks['js8'] == 0
    as_found(g)


def test_f3_m1_the_link_drops_just_after_the_sideband_changed(rig):
    g = rig()
    g.radio.st.update(rx_hz=14250000, tx_hz=14250000, mode=1)
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        old(m, seq, f)
        if m == T.JS8_CTL and not f['mode'] and r.opens == 1:
            assert r.st['mode'] == 0
            r.drop()
    r.answer = answer
    assert g.stop() == 0 and r.opens == 2
    assert (r.st['rx_hz'], r.st['mode'], r.rows[listen.DECODING], r.rows[listen.TX_LOCK]) == (14250000, 1, 1, 0) and 'The radio is as found.' in last(g)


PERSONS = {'knob': (lambda r: r.st.update(rx_hz=7079000, tx_hz=7079000), 'the dial was changed'), 'mode': (lambda r: r.st.update(mode=0), 'the mode was changed'),
           'filter': (lambda r: r.st.update(filter_hz=500), 'the filter width was changed'), 'split': (lambda r: r.st.update(flags=r.st['flags'] | 2), 'split was changed'),
           'power': (lambda r: r.st.update(power_step=9), 'the power step was changed'), 'rit': (lambda r: r.st.update(rit_hz=20), 'RIT was changed'),
           'volume': (lambda r: r.push(T.SETTING, item=listen.ITEM + 77, flags=3, value=12, min=0, max=30, text='12'), 'a setting was changed at the radio (row 0x404D, now 12)'),
           'screen': (lambda r: setattr(r, 'dark', False), 'dark screen lit'), 'LEFT': (lambda r: r.set_access(0, 6), 'control was taken back')}


@pytest.mark.parametrize('who', PERSONS)
def test_f3_m3_somebody_at_the_radio_ends_it_for_good(rig, who):
    g = rig()
    r = g.radio
    r.dark = True
    r.st.update(power_step=5, rit_hz=0)

    def with_tail(seq=0):                   # STATE with the 1.6 fields
        lock = listen.F_LOCK if r.rows[listen.TX_LOCK] else 0
        r.pushed = r.now()
        head = oproto.encode_payload(T.STATE, {**{k: v for k, v in r.st.items() if k not in ('power_step', 'rit_hz')}, 'flags': r.st['flags'] & ~listen.F_LOCK | lock})
        r.raw(T.STATE, head[:14] + struct.pack('<Bhh', r.st['power_step'], r.st['rit_hz'], 0), seq)
    r.state = with_tail
    g.go()
    g.listening()
    until(lambda: g.r.left and g.r.dark and not g.r.own())
    r.later(lambda: PERSONS[who][0](r))
    assert g.ended() == listen.PERSON and not listen.EXITS[listen.PERSON][0]
    assert PERSONS[who][1] in last(g) and r.st['rx_hz'] in (7078000, 7079000)       # left where the person has it


def test_f3_m3_what_the_radio_does_after_a_request_is_no_person(rig):
    g = rig()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        old(m, seq, f)
        if m == T.JS8_CTL and f['mode']:    # its Mode row follows, and its filter
            r.push(T.SETTING, item=listen.ITEM + 5, flags=3, value=3, min=0, max=20, text='JS8')
            r.st.update(filter_hz=3000)
    r.answer = answer
    g.go()
    g.listening()
    until(lambda: not g.r.own())
    time.sleep(0.3)
    assert g.stop() == 0


@pytest.mark.parametrize('ended_by', [0, 1, 2, 3])
@pytest.mark.parametrize('how', ['the run goes on', 'the run was cut off too', 'at the end'])
def test_f3_m3_off_and_on_ends_it_and_a_crash_of_the_radio_does_not(rig, how, ended_by, monkeypatch):
    monkeypatch.setattr(threading, 'excepthook', lambda *_: None)
    g = rig(unattended=how == 'the run was cut off too')
    g.r.OWN = 0
    g.go()
    g.listening()
    until(lambda: g.r.left)
    r = g.radio

    def restart():
        r.rows.update({listen.DECODING: 0, listen.TX_LOCK: 0} if ended_by in (1, 2) else {})    # what it had saved before
        r.restart(ended_by, **(HOME if ended_by in (1, 2) else {}))
    if how == 'at the end':
        old = r.answer

        def answer(m, seq, f):
            if m == T.JS8_CTL and r.opens == 1:
                restart()
            else:
                old(m, seq, f)
        r.answer = answer
        code = g.stop()
    elif how == 'the run was cut off too':
        crashed(g)
        r.later(restart)
        until(lambda: r.opens == 2)
        g.new()
        g.go()
    else:
        r.later(restart)
        until(lambda: g.r.drops == 1)
    if ended_by in (1, 2):
        if how != 'at the end':
            until(lambda: g.said.count('listening on 7.0780') == 2)
            assert r.rows[listen.TX_LOCK] == 1
            code = g.stop()
            assert 'the radio restarted by itself (%s): going on' % ('a fault in it' if ended_by == 1 else 'its watchdog') in g.said
        assert code == 0
        as_found(g)
    else:
        assert (g.ended() if how != 'at the end' else code) == listen.PERSON
        n = [i for i, (m, _) in enumerate(r.got) if m == T.HELLO][-1]
        assert not [m for m, _ in r.got[n:] if m in (T.STATE_SET, T.SET_VALUE, T.JS8_CTL, T.FT8_CLOCK)]
        assert ('switched off and on, or lost its power' if not ended_by else 'through its rescue') in last(g) and 'TX lock is on.' in last(g)
        assert 'turn TX lock off at the radio' in last(g)


def test_f3_m3_a_plain_usb_drop_and_a_long_uptime_are_no_restart(rig):
    g = rig()
    g.radio.booted = time.monotonic() - 2 ** 32 / 1000 + 1.5        # the uptime starts over during the run
    g.go()
    g.listening()
    time.sleep(2)
    g.radio.later(g.radio.drop)
    until(lambda: g.r.drops == 1)
    g.listening()
    assert g.stop() == 0
    as_found(g)


def test_f3_m3_a_radio_that_can_not_say_how_it_restarted(rig):
    g = rig()
    g.radio.caps2 = 0
    g.go()
    g.listening()
    g.radio.later(g.radio.drop)
    assert g.ended() == listen.PERSON and 'can not say whether somebody switched it off and on' in last(g) and 'TX lock is on.' in last(g)


def test_f3_m3_off_and_on_after_a_key_up_keeps_tx_lock_for_good(rig):
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.PTT and r.opens == 1:
            r.restart(0, flags=0)
        else:
            old(m, seq, f)
    r.answer = answer
    r.later(lambda: r.st.update(flags=1))
    assert g.ended() == listen.KEYED
    with open(g.out + '/found.json') as f:
        assert json.load(f)['tx_lock'] == 1
    assert r.rows[listen.TX_LOCK] == 1


def test_f3_l1_cut_off_before_tx_lock_is_on_is_no_person(rig, monkeypatch):
    monkeypatch.setattr(threading, 'excepthook', lambda *_: None)
    g = rig(unattended=True)
    r, old, there = g.radio, g.radio.answer, threading.Event()

    def answer(m, seq, f):
        if m == T.SET_VALUE and f['item'] == listen.TX_LOCK and not there.is_set():
            there.set()                     # it never gets there
        else:
            old(m, seq, f)
    r.answer = answer
    g.r.sink, sink = None, g.r.sink
    g.r.sink = lambda m, f: 1 / 0 if there.is_set() else sink(m, f)
    g.r.finish = lambda stop: (_ for _ in ()).throw(SystemExit)
    g.go()
    until(there.is_set)
    g.th.join(5)
    g.r.close()
    assert os.path.exists(g.out + '/found.json') and r.rows[listen.TX_LOCK] == 0
    g.new()
    g.go()
    g.listening()
    assert g.stop() == 0
    as_found(g)


def test_f3_l2_control_gone_without_a_word(rig):
    """no ACCESS came: the ERROR 4 to the next request says it"""
    g = rig()
    g.r.CHECK = 0.2
    g.go()
    g.listening()
    g.radio.later(lambda: setattr(g.radio, 'access', 0))
    assert g.ended() == listen.PERSON and 'this link has no control any more' in last(g)
    assert not [p for p in g.sent(T.CONTROL)[1:] if p == b'\1']         # not asked for again


def test_f3_l3_a_print_that_fails_leaves_the_files(rig, monkeypatch):
    g = rig()

    def full(*_, **__):
        raise OSError(28, 'No space left on device')
    monkeypatch.setattr(listen, 'print', full, raising=False)
    g.go()
    g.listening()
    assert g.stop() == 0
    assert 'The radio is as found.' in last(g)


def test_f3_l4_a_fault_and_then_somebody_does_not_start_again(rig):
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.JS8_CTL:
            r.st.update(rx_hz=14250000, tx_hz=14250000)
        old(m, seq, f)
    r.answer = answer
    g.r.limits = lambda: 1 / 0
    assert g.ended() == listen.PERSON
    assert 'a fault in this program' in last(g) and 'the dial was changed at the radio' in last(g) and r.st['rx_hz'] == 14250000


def test_f3_left_pressed_during_the_put_back_is_not_asked_again(rig):
    g = rig()
    g.go()
    g.listening()
    r, old = g.radio, g.radio.answer

    def answer(m, seq, f):
        if m == T.JS8_CTL and r.access:
            r.set_access(0, 6)
        else:
            old(m, seq, f)
    r.answer = answer
    assert g.stop() == listen.PERSON
    assert len([p for p in g.sent(T.CONTROL) if p == b'\1']) == 1 and 'control was taken back' in last(g) and 'TX lock is on.' in last(g)


def test_f3_m2_every_exit_is_in_the_table():
    """each Stop names a code of EXITS, only a fault here starts the service again, and the command's list agrees"""
    with open(os.path.join(HERE, 'listen.py')) as f:
        tree = ast.parse(f.read())
    codes = {n.args[2] for n in ast.walk(tree) if isinstance(n, ast.Call) and getattr(n.func, 'id', '') == 'Stop'}
    names = {x.id for c in codes for x in ast.walk(c) if isinstance(x, ast.Name)} - {'stop'}
    assert not [c for c in codes if isinstance(c, ast.Constant)] and names <= {'DONE', 'FAULT', 'PERSON', 'KEYED', 'LINK', 'SUPPLY'}
    assert sorted(listen.EXITS) == list(range(6)) and [c for c, (again, _) in listen.EXITS.items() if again] == [listen.FAULT]
    kept = re.search(r'RestartPreventExitStatus=([\d ]+)', listen.__doc__).group(1).split()
    assert [int(c) for c in kept] == [c for c, (again, _) in listen.EXITS.items() if c and not again]


RUN = """import os, sys
sys.path.insert(0, %r)
import listen
R = listen.Runner
R.POLL, R.RETRY, R.SETTLE, R.LOW_FOR, R.OWN, R.FINISH_FOR = 0.05, 0.2, 0.4, 0.5, 0.2, 4
limits = R.limits
R.limits = lambda s: 1 / 0 if os.path.exists(s.a.out + '/FAULT') else limits(s)
sys.exit(listen.start(sys.argv[1:]))"""


@pytest.mark.parametrize('disk', ['room', 'full'])
@pytest.mark.parametrize('how, code', [('STOP', 0), ('signal', 0), ('fault', 1), ('person', 2), ('off and on', 2), ('key-up', 3), ('link', 4), ('supply', 5)])
def test_f3_m2_every_exit_with_a_full_disk(rig, how, code, disk):
    """the program itself: with the disk full its code is the same one, never Python's own 120"""
    g = rig()
    r = g.radio
    (tty_out, log) = ('/dev/full', None) if disk == 'full' else (g.out + '/run.log', g.out + '/run.log')
    with open(tty_out, 'w') as f:
        p = subprocess.Popen([sys.executable, '-I', '-c', RUN % HERE, '--port', g.a.port, '--out', g.out, '--schedule', os.path.join(HERE, 'listen-schedule.txt'),
                              '--keep-messages', '--keep-free', '0', '--unattended', '--lost-hours', '0.00001'], stdout=f, stderr=f)
    try:
        until(lambda: r.rows[listen.DECODING] >= listen.JS8_FIRST and r.up, 20)
        sub = r.rows[listen.DECODING] - listen.JS8_FIRST
        r.later(lambda: r.message([], 'HI BOB', sub=sub))
        time.sleep(0.7)
        if disk == 'full':                  # no file grows any more
            resource.prlimit(p.pid, resource.RLIMIT_FSIZE, (0, resource.getrlimit(resource.RLIMIT_FSIZE)[1]))
        {'STOP': lambda: open(g.out + '/STOP', 'w').close(), 'signal': p.terminate, 'fault': lambda: open(g.out + '/FAULT', 'w').close(),
         'person': lambda: r.later(lambda: r.st.update(rx_hz=14250000, tx_hz=14250000)), 'off and on': lambda: r.later(lambda: r.restart(0)),
         'key-up': lambda: r.later(lambda: r.st.update(flags=1)), 'link': lambda: r.later(lambda: r.drop(back=False)),
         'supply': lambda: setattr(r, 'volts', 10900)}[how]()
        assert p.wait(30) == code
    finally:
        p.kill()
    if log:
        with open(log) as f:
            assert 'ended: ' in f.read().splitlines()[-1]


@pytest.mark.parametrize('why', ['schedule', 'found', 'repository', 'usage'])
def test_f3_m2_a_start_refused_is_not_tried_again(rig, tmp_path, why):
    g = rig()
    (tmp_path / 'sch').write_text('nothing\n' if why == 'schedule' else '0000-2400 7.078 normal\n')
    if why == 'found':
        with open(g.out + '/found.json', 'w') as f:
            f.write('{')
    if why == 'repository':
        os.makedirs(g.out + '/.git')
    argv = ['--out', g.out] + (['--port', g.a.port, '--schedule', str(tmp_path / 'sch')] if why != 'usage' else [])
    p = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'listen.py'), *argv], capture_output=True, text=True, timeout=20)
    assert p.returncode == listen.PERSON and p.stderr


# --- a restart by itself, and --status --------------------------------------------------------------------------------
def crashed(g):
    """killed while listening: the port goes, the files stay"""
    until(lambda: g.r.left)
    g.r.sink = g.r.s.sink = lambda *_: 1 / 0
    g.r.finish = lambda stop: (_ for _ in ()).throw(SystemExit)
    g.th.join(5)
    g.r.close()
    assert os.path.exists(g.out + '/found.json') and g.radio.rows[listen.TX_LOCK] == 1


@pytest.mark.parametrize('used', [False, True])
def test_a_restart_by_itself(rig, used, monkeypatch):
    """the radio as it was left: goes on, and the end puts back the first run's. Used since: left alone"""
    monkeypatch.setattr(threading, 'excepthook', lambda *_: None)
    g = rig(unattended=True)
    g.go()
    g.listening()
    crashed(g)
    if used:
        g.radio.st.update(rx_hz=14250000, tx_hz=14250000)
    n = len(g.radio.got)
    g.new()
    g.go()
    if used:
        assert g.ended() == 2 and g.radio.st['rx_hz'] == 14250000
        assert not [m for m, _ in g.radio.got[n:] if m in (T.STATE_SET, T.SET_VALUE, T.JS8_CTL)]
        assert 'somebody has the radio' in last(g) and 'TX lock is on.' in last(g) and '3.7000 MHz' in last(g)
    else:
        g.listening()
        assert g.stop() == 0
        as_found(g)


def test_a_restart_waits_for_a_radio_that_does_not_answer(rig, monkeypatch):
    monkeypatch.setattr(threading, 'excepthook', lambda *_: None)
    g = rig(unattended=True)
    g.go()
    g.listening()
    crashed(g)
    r = g.radio
    r.later(lambda: r.drop(back=False))
    until(lambda: r.fd == -1)
    g.new()
    g.go()
    until(lambda: g.r.drops == 1)
    r.later(r.plug)
    g.listening()
    assert g.stop() == 0
    as_found(g)


def test_status(rig, capfd, monkeypatch):
    monkeypatch.setattr(threading, 'excepthook', lambda *_: None)

    def says(running=False):
        one = listen.hold_lock(g.out) if running else None
        capfd.readouterr()
        assert listen.main(['--status', '--out', g.out]) == 0
        if one:
            one.close()
        return capfd.readouterr().out.splitlines()
    g = rig()
    assert 'no run left anything' in says()[0] and 'so far: 0.0 hours listened, 0 messages, 0 words' in says()[1]
    g.r.CHECK = 0.1
    g.t = time.time()
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.message([], 'HI BOB', **{'from': 'W1AW'}))
    until(lambda: g.r.counts.total.get('messages') == 1)
    opens = len(g.sent(T.HELLO))
    assert re.match(r'running: listening on 7\.0780 MHz, JS8 normal\. TX lock is on, .*To do: nothing\.$', says(True)[0])
    crashed(g)
    assert re.search(r'not running: it was cut off, last heard of .* TX lock is on unless .* To do: run --restore\.', says()[0])
    g.new(restore=True)
    g.go()
    assert g.ended() == 0
    assert 'not running' in says()[0] and last(g) in says()[0] and 'TX lock is off. To do: nothing.' in says()[0]
    g.new()
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.message([], 'HI BOB', **{'from': 'W1AW'}))
    until(lambda: g.r.counts.total.get('messages') == 1)
    assert g.stop() == 0
    assert says()[1].startswith('so far: 0.0 hours listened, 1 messages, 2 words') and len(g.sent(T.HELLO)) == opens + 2


def test_a_damaged_found_file_says_what_to_do(rig):
    g = rig()
    with open(g.out + '/found.json', 'w') as f:
        f.write('{"rx_hz": 37')
    with pytest.raises(SystemExit, match='TX lock may be on. To do: '):
        g.new()


def test_every_speed_that_the_radio_hears(rig):
    """messages of two speeds with their frames in turns, at one offset: each joined from its own speed's lists, and kept"""
    g = rig(keep_messages=True)
    g.go()
    g.listening((7078000, 0))
    (a, text), (b, other) = frames_of('Signal report 559'), frames_of('Good morning Dave')
    r = g.radio

    def both():
        for i in range(max(len(a), len(b))):
            for sub, slot, fr in (0, 100, a), (1, 700, b):
                if i < len(fr):
                    r.push(T.JS8_LIST, slot=slot + i, sub=sub, flags=1, lines=[dict(snr=-7, dt_cs=0, hz=1000, bits=fr[i][1], text=fr[i][0])])
        for sub, slot, t in (1, 700, other), (0, 100, text):
            r.message([], t, slot=slot, sub=sub)
    r.later(both)
    until(lambda: g.r.counts.total.get('messages') == 2)
    assert g.stop() == 0
    got = {m['submode']: m for m in js8_keep.read(g.out + '/messages-2026-12-21.jsonl')}
    assert sorted(got) == ['fast', 'normal'] and [len(got[s]['frames']) for s in ('normal', 'fast')] == [len(a), len(b)]
    assert (got['normal']['text'].rstrip(), got['fast']['text'].rstrip()) == (text.rstrip(), other.rstrip())
    h = next(iter(g.r.counts.d['by_hour'].values()))
    assert h['heard_speed'] == {'normal': len(a), 'fast': len(b)}


# --- the messages kept ------------------------------------------------------------------------------------------------
def test_keep_messages(rig):
    """each message whole, with its frames; off unless asked for"""
    g = rig(keep_messages=True)
    g.go()
    g.listening()
    frames, text = frames_of('Signal report 559')
    short = text.replace('DIPOLE', '?')
    g.radio.later(lambda: g.radio.message(frames, short, **{'from': 'KN4CRD', 'to': 'VE1ABC'}))
    g.radio.later(lambda: g.radio.message([], 'CQ DX FN84', slot=902, flags=3, grid='FN84', **{'from': 'W1AW'}))
    until(lambda: g.r.counts.total.get('messages') == 2)
    assert g.stop() == 0
    got = list(js8_keep.read(g.out + '/messages-2026-12-21.jsonl'))
    assert len(got) == 2 and os.stat(g.out + '/messages-2026-12-21.jsonl').st_mode & 0o077 == 0
    m = got[0]
    assert m['frames'] == [[100 + i, 1000, -7, b, c] for i, (c, b) in enumerate(frames)]
    assert (m['utc'], m['dial'], m['submode'], m['hz'], m['snr'], m['from'], m['to']) == ('2026-12-21T00:00:00Z', 7078000, 'normal', 1000, -7, 'KN4CRD', 'VE1ABC')
    assert (m['text'].rstrip(), m['radio_text'], m['release']) == (text.rstrip(), short, 'dev')
    assert got[1]['text'] is None and got[1]['radio_text'] == 'CQ DX FN84'


def test_nothing_is_kept_unless_asked(rig):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.message([], 'HI BOB', **{'from': 'W1AW'}))
    until(lambda: g.r.counts.total.get('messages') == 1)
    assert g.stop() == 0 and not glob.glob(g.out + '/messages*')


def test_keeper_days_crashes_and_a_full_disk(tmp_path):
    d, said = str(tmp_path), []
    with open(d + '/messages-2026-12-20.jsonl', 'w') as f:
        f.write('{"a": 1}\n{"a": 2}\n{"a": 3, "te')                 # a crash in the middle of a line
    with open(d + '/messages-2026-12-21.jsonl', 'w') as f:
        f.write('{"a": 4}\n{"a"')
    k = js8_keep.Keeper(d, 0, said.append)
    k.add('2026-12-21', {'a': 5, 'text': 'caf\u00e9 \n'})
    k.close()
    assert [m['a'] for m in js8_keep.read(d + '/messages-2026-12-20.jsonl.gz')] == [1, 2]
    assert [m['a'] for m in js8_keep.read(d + '/messages-2026-12-21.jsonl')] == [4, 5]
    assert not os.path.exists(d + '/messages-2026-12-20.jsonl') and not glob.glob(d + '/*.new')
    k.add('2026-12-22', {'a': 6})           # the day is over
    k.close()
    assert [m['a'] for m in js8_keep.read(d + '/messages-2026-12-21.jsonl.gz')] == [4, 5] and not said
    full = js8_keep.Keeper(d, 10 ** 18, said.append)
    assert not full.add('2026-12-22', {'a': 7}) and not full.add('2026-12-22', {'a': 8}) and len(said) == 1
    full.floor = 0
    assert not full.add('2026-12-22', {'a': 9})
    full.look_again()
    assert full.add('2026-12-22', {'a': 10})
    full.close()
    assert [m['a'] for m in js8_keep.read(d + '/messages-2026-12-22.jsonl')] == [6, 10]
    # a day packed before a crash could remove it: the same content isn't kept twice, other content is never lost
    for day, text in (('2026-12-01', '{"a": 1}\n'), ('2026-12-02', '{"a": 2}\n')):
        with gzip.open(d + '/messages-%s.jsonl.gz' % day, 'wt') as f:
            f.write('{"a": 1}\n')
        with open(d + '/messages-%s.jsonl' % day, 'w') as f:
            f.write(text)
    k = js8_keep.Keeper(d, 0, said.append)
    k.add('2026-12-22', {'a': 11})
    k.close()
    assert not os.path.exists(d + '/messages-2026-12-01.jsonl')
    assert [m['a'] for m in js8_keep.read(d + '/messages-2026-12-02.jsonl')] == [2]


def test_a_full_disk_stops_the_keeping_not_the_listening(rig):
    g = rig(keep_messages=True, keep_free=10 ** 9)
    g.go()
    g.listening()
    for i in range(2):
        g.radio.later(lambda i=i: g.radio.message([], 'HI BOB', slot=i, **{'from': 'W1AW'}))
    until(lambda: g.r.counts.total.get('messages') == 2)
    assert g.stop() == 0 and not glob.glob(g.out + '/messages*')
    assert g.counts()['by_hour']['40m 00']['messages_not_kept'] == 2


def test_nothing_here_can_send_what_it_hears():
    """the tool's own files import nothing that reaches a network or another program"""
    ok = set('argparse datetime fcntl glob zlib gzip json os re select shutil signal struct sys termios threading time tty hashlib js8_count js8_keep gen_tables pmr171'.split())
    for name in ('listen.py', 'js8_count.py', 'js8_keep.py'):
        with open(os.path.join(HERE, name), encoding='utf-8') as f:
            text = f.read()
        for n in ast.walk(ast.parse(text)):
            for mod in [a.name for a in n.names] if isinstance(n, ast.Import) else [n.module] if isinstance(n, ast.ImportFrom) else []:
                assert mod.split('.')[0] in ok, (name, mod)
        assert not re.search(r'os\.(system|popen|exec|spawn|posix_spawn)|__import__|importlib', text)


def test_the_output_never_goes_in_a_repository(tmp_path):
    os.makedirs(tmp_path / 'repo' / '.git')
    with pytest.raises(SystemExit, match='repository'):
        listen.main(['--port', '/dev/null', '--schedule', os.path.join(HERE, 'listen-schedule.txt'), '--out', str(tmp_path / 'repo' / 'a')])
    assert not os.path.exists(tmp_path / 'repo' / 'a')


def test_the_counts(rig, capfd):
    """Whole messages through the pty: names and words off the list are words, calls and grids are counted by kind, and
    no message's text is printed."""
    g = rig()
    g.go()
    g.listening()
    r, n = g.radio, 0
    for start in ('Thanks for the call VE1ABC', 'Hello K1XYZ', 'Signal report 559', 'Good morning Dave'):
        for who in ('KN4CRD', 'VE3XYZ', 'W1AW'):
            frames, text = frames_of(start)
            r.later(lambda a=frames, t=text, w=who, s=100 + 20 * n: r.message(a, t, slot=s, **{'from': w}))
            n += 1
    r.later(lambda: r.message([], 'HI BOB KN4CRD ? ZORBLAX', slot=900, to='VE1ABC', **{'from': 'KN4CRD'}))      # the radio's text alone
    r.later(lambda: r.message([], '', slot=901, cmd=25, num=-12, to='VE1ABC', **{'from': 'KN4CRD'}))
    r.later(lambda: r.message([], 'CQ DX FN84', slot=902, flags=3, grid='FN84', **{'from': 'KN4CRD'}))
    until(lambda: g.r.counts.total.get('messages') == n + 3)
    assert g.stop() == 0
    c = g.counts()
    seen = capfd.readouterr()
    for bad in ('KN4CRD', 'FN84', 'BOB', 'DIPOLE', 'DAVE'):
        assert bad not in (seen.out + seen.err).upper(), bad
    h = c['by_hour']['40m 00']
    assert h['reports'] == {'-12': 1} and h['commands'] == {'SNR': 1} and h['cq'] == 1
    assert h['kinds']['callsign'] == 7 and h['kinds']['grid'] == 3 and 'name' not in h['kinds']
    assert c['words']['ANTENNA'] == {'n': 3, '?': 0, 'by': {'40m 00': 3}, 'stations': 3, 'repeat': 0, 'relay': 0}
    assert c['words']['DAVE']['n'] == 3 and c['words']['BOB']['n'] == 4 and c['other_words']['ZORBLAX']['n'] == 1
    assert not [w for t in ('words', 'other_words') for w in c[t] if js8_count.CALL.fullmatch(w)]
    assert c['pairs']['DIPOLE AT'] == {'40m 00': 3}                 # from three stations
    assert h['frames'] > n and h['heard_snr']['-7'] == h['frames']
    assert 'not_counted' not in h
    # L5: with no frames a "?" may be a real question mark, so it isn't counted as a word shown so
    assert 'words_shown_as_?' not in h and h['kinds']['unread'] == 1


def test_m5_stations_repeats_and_relays(js8, tmp_path):
    p = str(tmp_path / 'c.json')
    c = js8_count.Counts(p, *js8)

    def msg(who, text, day='d1'):
        c.message('40m 00', day, {'sub': 0, 'slot': 0, 'hz': 1000, 'flags': 0, 'cmd': 255, 'num': 0, 'from': who, 'to': 'VE1ABC', 'text': text})
    for _ in range(20):
        msg('KN4CRD', 'SOLAR PANEL WORKING')
    msg('KN4CRD', 'SOLAR POWER')
    msg('W1AW', 'SOLAR PANEL WORKING *DE* KN4CRD')
    assert c.d['words']['SOLAR'] == {'n': 2, '?': 0, 'by': {'40m 00': 2}, 'stations': 1, 'repeat': 19, 'relay': 1}
    c.save()
    c = js8_count.Counts(p, *js8)           # a restart the same day forgets nothing
    msg('KN4CRD', 'SOLAR PANEL WORKING')
    msg('VE3XYZ', 'SOLAR PANEL WORKING')
    w = c.d['words']['SOLAR']
    assert (w['n'], w['stations'], w['repeat']) == (3, 2, 20)
    msg('KN4CRD', 'SOLAR PANEL WORKING', 'd2')
    assert (w['n'], w['stations'], w['repeat']) == (4, 3, 20)
    h = c.d['by_hour']['40m 00']
    assert (h['repeats'], h['relays'], h['messages']) == (20, 1, 25)


def test_counts_of_two_releases_do_not_mix(rig):
    g = rig()
    for rel in (b'dev-1', b'dev-1', b'dev-2'):
        g.radio.release = rel
        g.new()
        g.go()
        g.listening()
        g.radio.later(lambda: g.radio.message([], 'HI BOB', **{'from': 'W1AW'}))
        until(lambda: g.r.counts.total.get('messages') == 1)
        assert g.stop() == 0
    old = json.load(open(g.out + '/counts-dev-1.json'))
    assert (old['release'], old['by_hour']['40m 00']['messages']) == ('dev-1', 2)
    assert (g.counts()['release'], g.counts()['by_hour']['40m 00']['messages']) == ('dev-2', 1)


def test_words_the_radio_shows_as_a_question_mark(js8, tmp_path):
    frames, text = frames_of('Signal report 559')
    c = js8_count.Counts(str(tmp_path / 'c.json'), *js8)
    short = text.replace('DIPOLE', '?')
    assert short != text
    for i, (chars, bits) in enumerate(frames):
        c.frames('40m 00', 'd', dict(sub=0, slot=i, lines=[dict(snr=0, hz=1000, bits=bits, text=chars)]))
    c.message('40m 00', 'd', {'sub': 0, 'slot': 0, 'hz': 1000, 'flags': 0, 'cmd': 255, 'num': 0, 'from': 'KN4CRD', 'to': '', 'text': short})
    assert c.d['words']['DIPOLE'] == {'n': 1, '?': 1, 'by': {'40m 00': 1}, 'stations': 1, 'repeat': 0, 'relay': 0}
    assert c.d['by_hour']['40m 00']['words_shown_as_?'] == 1
    assert not c.d['pairs'] and c.held                              # one station: no pair is stored


@pytest.mark.parametrize('how', ['STOP', 'signal'])
def test_the_command_itself(rig, how):
    """the program as it is started, ended by the STOP file and by a signal"""
    g = rig()
    p = subprocess.Popen([sys.executable, '-I', os.path.join(HERE, 'listen.py'), '--port', g.a.port, '--out', g.out,
                          '--schedule', os.path.join(HERE, 'listen-schedule.txt'), '--keep-messages', '--keep-free', '0'], stdout=subprocess.PIPE, text=True)
    try:
        until(lambda: g.radio.rows[listen.DECODING] >= listen.JS8_FIRST and g.radio.up, 20)
        second = subprocess.run(p.args, capture_output=True, text=True, timeout=20)
        assert second.returncode and 'another listen.py' in second.stderr
        sub = g.radio.rows[listen.DECODING] - listen.JS8_FIRST
        until(lambda: glob.glob(g.out + '/messages-*') or g.radio.later(lambda: g.radio.message([], 'HI BOB', sub=sub)) or time.sleep(0.3))
        if how == 'STOP':
            open(g.out + '/STOP', 'w').close()
        else:
            p.terminate()
        out = p.communicate(timeout=20)[0]
    finally:
        p.kill()
    assert p.returncode == 0 and 'The radio is as found.' in out
    as_found(g)
    never_keys(g)
    kept = os.path.basename(glob.glob(g.out + '/messages-*.jsonl')[0])
    assert len(list(js8_keep.read(g.out + '/' + kept))) == 1
    assert all(os.stat(g.out + '/' + f).st_mode & 0o077 == 0 for f in ('counts.json', 'hourly.txt', 'daily.txt', kept))


# --- the image of 25 Dec 2026 (8e7682f23) -----------------------------------------------------------------------------
def test_n1_the_clocks_rows_are_no_person(rig):
    g = rig()
    g.go()
    g.listening()
    until(lambda: g.r.left and not g.r.own())
    for item in (0x101B, 0x101C, 0x101D):
        g.radio.later(lambda i=item: g.radio.switch(i, 7))
    time.sleep(0.4)
    assert g.r.tuned and g.code is None
    assert g.stop() == 0
    as_found(g)


@pytest.mark.parametrize('head', [(1,), (0, 0, 5), (0, 1), None])
def test_n2_a_wspr_beacon_at_the_start_refuses(rig, head):
    g = rig()
    g.radio.caps2 |= listen.CAP2_WSPR
    g.radio.wspr = bytes(head) + g.radio.wspr[len(head):] if head else None
    g.go()
    assert g.ended() == listen.PERSON
    assert ('the WSPR beacon is on' if head else 'the WSPR beacon can not be read') in last(g)
    assert not g.sent(T.STATE_SET) and not g.sent(T.SET_VALUE)      # nothing was changed


@pytest.mark.parametrize('run', [1, 2, 3])
def test_n3_a_wspr_beacon_during_a_run_ends_it(rig, run):
    g = rig()
    r = g.radio
    r.caps2 |= listen.CAP2_WSPR
    g.go()
    g.listening()
    r.later(lambda: r.beacon(run, 0, 5))
    assert g.ended() == (listen.PERSON if run == 1 else listen.KEYED)
    assert 'WSPR beacon' in last(g) and 'TX lock is left on' in last(g) and r.rows[listen.TX_LOCK] == 1
    assert run == 1 or b'\0' in g.sent(T.PTT)       # which ends a beacon and its schedule too
    r.beacon(0, 0, 0)
    lock_never_lifted(g)
    never_keys(g)


def test_n3_a_wspr_beacon_that_is_off_ends_nothing(rig):
    g = rig()
    g.radio.caps2 |= listen.CAP2_WSPR
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.beacon(0, 4))     # it can't go now, and none is on
    time.sleep(0.3)
    assert g.stop() == 0
    as_found(g)


@pytest.mark.parametrize('code', listen.TRIPS)
def test_n4_a_key_up_a_protection_ended_is_one(rig, code):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(lambda: g.radio.push(T.PTT_STATE, on=0, reason=1, txcheck=code))
    assert g.ended() == listen.KEYED and 'code %d' % code in last(g)
    assert g.radio.rows[listen.TX_LOCK] == 1


def test_n4_a_refused_key_up_ends_nothing(rig):
    g = rig()
    g.go()
    g.listening()
    for code in (3, 62, 63, 64, 65):
        g.radio.later(lambda c=code: g.radio.push(T.PTT_STATE, on=0, reason=1, txcheck=c))
    until(lambda: g.r.blocked == 5)
    assert g.stop() == 0
    as_found(g)


def test_n5_todays_longer_state_is_read(rig):
    """29 bytes, with the watts and the least for an SWR trip, and flag 6: TX lock and a key-up are still seen"""
    g = rig()
    r = g.radio

    def state(seq=0):
        lock = listen.F_LOCK if r.rows[listen.TX_LOCK] else 0
        r.pushed = r.now()
        head = oproto.encode_payload(T.STATE, {**r.st, 'flags': r.st['flags'] & ~listen.F_LOCK | lock | 0x40})
        r.raw(T.STATE, head[:14] + struct.pack('<BhhBBHHHH', 1, 0, 0, 30, 25, 9, 200, 13, 13), seq)
    r.state = state
    g.go()
    g.listening()
    until(lambda: g.r.left and g.r.left['power_step'] == 1 and g.r.left['flags'] == 0x40 | listen.F_LOCK)
    r.later(lambda: r.st.update(flags=1))
    assert g.ended() == listen.KEYED


def test_n6_the_run_ends_by_itself_at_the_time_given(rig):
    g = rig()
    g.a.until = MON0 + 100
    g.go()
    g.listening()
    time.sleep(0.2)
    assert g.code is None
    g.t = MON0 + 100
    assert g.ended() == 0 and 'the end time given has come' in last(g)
    as_found(g)
    assert listen.utc('2026-12-26T13:00') == 1798290000
    with pytest.raises(SystemExit):
        listen.main(['--port', 'x', '--schedule', 'x', '--until', 'tomorrow'])


def test_n6_the_command_under_the_radios_lock(rig, tmp_path):
    """as the service starts it, tools/radiolock.py around it: it holds the lock, and lets go of it at the STOP file"""
    g = rig()
    env = dict(os.environ, OPENPMR_RADIO_LOCK=str(tmp_path / 'radio.lock'), OPENPMR_RADIO_LOCK_WAIT='1')
    lock = [sys.executable, '-I', os.path.join(HERE, '..', 'radiolock.py')]
    p = subprocess.Popen(lock + ['run', '--', sys.executable, '-I', os.path.join(HERE, 'listen.py'), '--port', g.a.port, '--out', g.out, '--schedule',
                                 os.path.join(HERE, 'listen-schedule.txt'), '--keep-messages', '--keep-free', '0', '--unattended', '--until', '2099-01-01T00:00'],
                         stdout=subprocess.PIPE, text=True, env=env)
    try:
        until(lambda: g.radio.rows[listen.DECODING] >= listen.JS8_FIRST and g.radio.up, 20)
        assert subprocess.run(lock + ['status'], capture_output=True, text=True, env=env).stdout.startswith('held: ')
        open(g.out + '/STOP', 'w').close()
        out = p.communicate(timeout=20)[0]
    finally:
        p.kill()
    assert p.returncode == 0 and 'The radio is as found.' in out
    assert subprocess.run(lock + ['status'], capture_output=True, text=True, env=env).stdout == 'free\n'
    as_found(g)


def test_guard_refuses_what_can_key():
    bad = [(T.PTT, b'\1'), (T.JS8_SEND, b'\1\xdc\5HELLO'), (T.JS8_SEND, b'\2\xdc\5'), (T.JS8_SEND, b'\4\1\0'), (T.FT8_SEND, b'\0' * 4),
           (T.TEXT_SEND, b'\1\0CQ'), (T.KEY, b'\x11\0\0'), (T.SET_STEP, b'\1\0\1'), (T.STATE_SET, b'\2' + bytes(4)), (T.STATE_SET, b'\x20\1'),
           (T.SET_VALUE, oproto.encode_payload(T.SET_VALUE, dict(item=listen.TX_LOCK, value=0))),
           (T.SET_VALUE, oproto.encode_payload(T.SET_VALUE, dict(item=listen.VOX, value=0)))]
    for m, p in bad:
        with pytest.raises(listen.Refused):
            listen.guard(m, p)


def test_a_test_never_opens_a_real_port(tmp_path):
    with pytest.raises(SystemExit):
        listen.Port('/dev/null')
