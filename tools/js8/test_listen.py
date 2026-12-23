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
import select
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
    """The radio's side of the link: the answers docs/protocol.md gives, and a record of every frame that came."""

    def __init__(self, link):
        super().__init__(daemon=True)
        self.link, self.got, self.do = link, [], []
        self.st = dict(HOME, tx_hz=HOME['rx_hz'], flags=0, filter_hz=2700, power_dw=0)
        self.no_decoder_row = False             # True: as the firmware is, the Digital decoding row on no page
        self.rows = {listen.TX_LOCK: 0, listen.VOX: 0, listen.APRS_BEACON: 0, listen.KISS: 0, listen.CW_BEACON: 0, listen.DECODING: 1}
        self.lock_works, self.lock_error, self.auto, self.auto_shown, self.max_hz = True, False, 0, True, 60000000
        self.volts, self.temp, self.answers, self.opens, self.end = 13800, 250, True, 0, False
        self.closed, self.unkeys, self.release, self.caps = False, True, b'dev', listen.CAPS | oproto.CAP_JS8_TX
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
        self.push(T.STATE, seq, **{**self.st, 'flags': self.st['flags'] & ~listen.F_LOCK | lock})

    def js8tx(self, seq=0, run=0):
        self.push(T.JS8_TX, seq, run=run, frame=0, frames=0, stop=0, flags=(self.auto if self.auto_shown else 0) << 1, hz=1500, wd_s=0, text='')

    def drop(self, back=True):
        os.close(self.fd)
        self.fd, self.up = -1, False
        if back:
            self.plug()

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
                self.push(T.METERS, signal_dbm_x10=-900, fwd_dw=0, swr_x100=0, battery_mv=self.volts, pa_temp_x10=self.temp)

    def close_session(self):
        """5 s without a frame (rtsrule.h): only HELLO is taken from here, all else gets ERROR 5"""
        self.closed, self.up = True, False

    def switch(self, item, on=1):
        """a row changed at the radio, and its push"""
        self.rows[item] = on
        self.push(T.SETTING, item=item, flags=3, value=on, min=0, max=8, text='x')

    def answer(self, m, seq, f):
        if self.closed and m != T.HELLO:
            self.push(T.ERROR, code=5, about_type=m, about_seq=seq, detail=0)
            return
        if m == T.PTT:
            if self.unkeys and not f['on']:
                self.st['flags'] &= ~1
            self.push(T.PTT_STATE, seq, on=self.st['flags'] & 1, reason=0, txcheck=0)
        elif m == T.HELLO:
            self.closed, caps = False, self.caps
            p = oproto.encode_payload(T.HELLO_ACK, dict(major=1, minor=6, max_payload=1024, model=1, variant=1, caps=caps, access=0))
            self.raw(T.HELLO_ACK, p + bytes([len(self.release)]) + self.release, seq)
            self.js8tx()
        elif m == T.CONTROL:
            self.push(T.ACCESS, seq, access=2 * f['want'], reason=1)
        elif m == T.SUBSCRIBE:
            self.push(T.SUBSCRIBED, seq, **{k: f[k] for k in ('stream', 'rate', 'points')})
            self.up = True
        elif m == T.STATE_GET:
            self.state(seq)
        elif m == T.STATE_SET:
            if f['mask'] & 1 and f['rx_hz'] <= self.max_hz:
                self.st['rx_hz'] = self.st['tx_hz'] = f['rx_hz']
            self.st['mode'] = f.get('mode', self.st['mode'])
            self.state(seq)
        elif m in (T.SET_GET, T.SET_VALUE):
            i = f['item']
            if i == listen.DECODING and self.no_decoder_row:
                self.push(T.ERROR, code=3, about_type=m, about_seq=seq, detail=0)
                return
            if i not in self.rows or m == T.SET_VALUE and i == listen.TX_LOCK and self.lock_error:
                self.push(T.ERROR, code=7, about_type=m, about_seq=seq, detail=0)
                return
            if m == T.SET_VALUE and (i != listen.TX_LOCK or self.lock_works):
                self.rows[i] = f['value']
            self.push(T.SETTING, seq, item=i, flags=1, value=self.rows[i], min=0, max=8, text='x')
        elif m == T.JS8_CTL:
            self.rows[listen.DECODING] = f['mode'] + 2 if f['mode'] else 0
            self.push(T.JS8_CTL, seq, **{k: f[k] for k in ('mode', 'offset_ms')})
        elif m == T.JS8_SEND:
            if f['action'] == 4:
                self.auto = f['value']
            self.js8tx(seq)
        elif m == T.FT8_CLOCK:
            self.push(T.FT8_STATE, seq, mode=0, clock=2, utc_ms=f['utc_ms'])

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
        a = argparse.Namespace(port=str(tmp / 'port'), out=self.out, lost_hours=24, min_volts=11.5, max_temp=50, restore=False, keep_messages=False, keep_free=0)
        for k, v in over.items():
            setattr(a, k, v)
        self.a, self.js8, self.sch = a, js8, listen.Schedule(schedule, 15)
        self.new()

    def new(self, restore=False):
        self.a.restore = restore
        self.r = listen.Runner(self.a, self.sch, js8_count.Counts(self.out + '/counts.json', *self.js8), now=lambda: self.t)
        self.r.POLL, self.r.RETRY, self.r.SETTLE, self.code = 0.05, 0.2, 0.4, None
        return self.r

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
    ok = set('argparse datetime fcntl gzip json os re select shutil signal struct sys termios threading time tty hashlib js8_count js8_keep gen_tables pmr171'.split())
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
