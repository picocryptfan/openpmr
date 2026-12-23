# SPDX-License-Identifier: GPL-3.0-or-later
"""listen.py against a stand-in radio on a pty: never a real port (OPENPMR_TEST makes listen.py refuse one).
Usage: python3 -I -m pytest -q -o tmp_path_retention_policy=none tools/js8/test_listen.py"""
import argparse
import calendar
import glob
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
        self.rows = {listen.TX_LOCK: 0, listen.VOX: 0, listen.APRS_BEACON: 0, listen.KISS: 0, listen.CW_BEACON: 0, listen.DECODING: 1}
        self.lock_works, self.lock_error, self.auto, self.auto_shown, self.max_hz = True, False, 0, True, 60000000
        self.volts, self.temp, self.answers, self.opens, self.end = 13800, 250, True, 0, False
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

    def answer(self, m, seq, f):
        if m == T.HELLO:
            caps = listen.CAPS | oproto.CAP_JS8_TX
            p = oproto.encode_payload(T.HELLO_ACK, dict(major=1, minor=6, max_payload=1024, model=1, variant=1, caps=caps, access=0))
            self.raw(T.HELLO_ACK, p + b'\x03dev', seq)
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
        a = argparse.Namespace(port=str(tmp / 'port'), out=self.out, lost_hours=24, min_volts=11.5, max_temp=50, restore=False)
        for k, v in over.items():
            setattr(a, k, v)
        self.a, self.js8, self.sch = a, js8, listen.Schedule(schedule, 15)
        self.new()

    def new(self):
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

    def go(text, after=False):
        return ' '.join(t or '<%s>' % k for k, t, _ in s.sort([(w, False) for w in text.split()], after))
    assert go('KN4CRD VE1ABC/P 4X1AB W1AW DE K1XYZ: 3DA0RS') == '<callsign> <callsign> <callsign> <callsign> DE <callsign> <callsign>'
    assert go('GRID FN84 FN84AB RR73 73') == 'GRID <grid> <grid> RR73 <number>'
    assert go('GOOD MORNING DAVE, COPY YOU') == 'GOOD MORNING <name> COPY YOU'
    assert go('MY NAME IS MIKE AND QTH') == 'MY NAME IS <name> AND QTH'
    assert go('JOHN SMITH HERE', True) == '<name> <name> HERE'
    assert go('VE1ABC BOB THE ANTENNA') == '<callsign> <name> THE ANTENNA'
    assert go('KILO NOVEMBER 4 CHARLIE ROMEO DELTA') == ' '.join(['<spelled>'] * 6)
    assert go('K N 4 C R D') == ' '.join(['<spelled>'] * 6)
    assert go('KN4... BOB') == '<cut> <name>'
    assert go('AT BOB@GMAIL.COM 5551234 IC7300 100MW') == 'AT <not_in_list> <number> <mixed> 100MW'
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
    g.a.restore = True
    g.new()
    g.go()
    assert g.ended() == 0
    as_found(g)


KEYUPS = {'state': lambda r: (r.st.update(flags=1), r.state()), 'tx_state': lambda r: r.raw(listen.TX_STATE, bytes(24)),
          'ptt': lambda r: r.push(T.PTT_STATE, on=1, reason=0, txcheck=0), 'js8': lambda r: r.js8tx(run=1)}


@pytest.mark.parametrize('how', KEYUPS)
def test_key_up_stops_the_run(rig, how):
    g = rig()
    g.go()
    g.listening()
    g.radio.later(lambda: KEYUPS[how](g.radio))
    if how == 'state':                      # it unkeys on the stop this program sends
        until(lambda: g.sent(T.PTT))
        g.radio.st['flags'] = 0
    assert g.ended() == 3
    assert b'\0' in g.sent(T.PTT) and b'\0\0\0' in g.sent(T.JS8_SEND)
    assert g.radio.rows[listen.TX_LOCK] == 1 and g.radio.st['rx_hz'] == HOME['rx_hz']
    assert 'TX lock is left on' in open(g.out + '/hourly.txt').read() and os.path.exists(g.out + '/found.json')
    never_keys(g)


@pytest.mark.parametrize('how', ['error', 'reads back off'])
def test_tx_lock_refused(rig, how):
    g = rig()
    g.radio.lock_error, g.radio.lock_works = how == 'error', how == 'error'
    g.go()
    assert g.ended() == 2
    assert g.r.tried is False and g.radio.st['rx_hz'] == HOME['rx_hz'] and g.r.cur is None
    assert 'TX lock' in open(g.out + '/hourly.txt').read()


@pytest.mark.parametrize('row', list(listen.OFF_ROWS) + ['auto', 'gone', 'keyed'])
def test_anything_that_may_key_refuses(rig, row):
    g = rig()
    if row == 'auto':
        g.radio.auto = 1
    elif row == 'gone':
        del g.radio.rows[listen.VOX]
    elif row == 'keyed':
        g.radio.st['flags'] = 1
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
    as_found(g)
    assert re.search(r'supply 13\.8-13\.8 V, PA 25 C at most, 0 frames', open(g.out + '/hourly.txt').read())
    assert '2026-12-21: ' in open(g.out + '/daily.txt').read()


def test_callsigns_grids_and_names_are_never_in_the_output(rig, capfd):
    """Whole messages go through the pty; no file and no printed line holds a call, a grid, a name or a message."""
    g = rig()
    g.go()
    g.listening()
    r, n = g.radio, 0
    for start in ('Thanks for the call VE1ABC', 'Hello K1XYZ', 'Signal report 559', 'Good morning Dave'):
        for who in ('KN4CRD', 'VE3XYZ', 'W1AW'):
            frames, text = frames_of(start)
            r.later(lambda a=frames, t=text, w=who, s=100 + 20 * n: r.message(a, t, slot=s, **{'from': w}))
            n += 1
    r.later(lambda: r.message([], 'HI BOB KN4CRD ?', slot=900, to='VE1ABC', **{'from': 'KN4CRD'}))      # the radio's text alone
    r.later(lambda: r.message([], '', slot=901, cmd=25, num=-12, to='VE1ABC', **{'from': 'KN4CRD'}))
    r.later(lambda: r.message([], 'CQ DX FN84', slot=902, flags=3, grid='FN84', **{'from': 'KN4CRD'}))
    until(lambda: g.r.counts.total.get('messages') == n + 3)
    assert g.stop() == 0
    c = g.counts()
    seen = capfd.readouterr().out + capfd.readouterr().err + ''.join(open(f).read() for f in glob.glob(g.out + '/*'))
    for bad in ('KN4CRD', 'VE3XYZ', 'W1AW', 'VE1ABC', 'K1XYZ', 'FN84', 'MIKE', 'BOB', 'DAVE'):
        assert bad not in seen.upper(), bad
    h = c['by_hour']['40m 00']
    assert h['reports'] == {'-12': 1} and h['commands'] == {'SNR': 1} and h['cq'] == 1
    assert h['kinds']['callsign'] == 7 and h['kinds']['name'] >= 10 and h['kinds']['grid'] == 3
    assert c['words']['ANTENNA'] == {'n': 3, '?': 0, 'by': {'40m 00': 3}}
    assert c['pairs']['DIPOLE AT'] == {'40m 00': 3}                 # from three stations
    assert h['frames'] > n and h['heard_snr']['-7'] == h['frames']
    assert 'not_counted' not in h


def test_words_the_radio_shows_as_a_question_mark(js8, tmp_path):
    frames, text = frames_of('Signal report 559')
    c = js8_count.Counts(str(tmp_path / 'c.json'), *js8)
    short = text.replace('DIPOLE', '?')
    assert short != text
    for i, (chars, bits) in enumerate(frames):
        c.frames('40m 00', 'd', dict(sub=0, slot=i, lines=[dict(snr=0, hz=1000, bits=bits, text=chars)]))
    c.message('40m 00', 'd', {'sub': 0, 'slot': 0, 'hz': 1000, 'flags': 0, 'cmd': 255, 'num': 0, 'from': 'KN4CRD', 'to': '', 'text': short})
    assert c.d['words']['DIPOLE'] == {'n': 1, '?': 1, 'by': {'40m 00': 1}}
    assert c.d['by_hour']['40m 00']['words_shown_as_?'] == 1
    assert not c.d['pairs'] and c.held                              # one station: no pair is stored


@pytest.mark.parametrize('how', ['STOP', 'signal'])
def test_the_command_itself(rig, how):
    """the program as it is started, ended by the STOP file and by a signal"""
    g = rig()
    p = subprocess.Popen([sys.executable, '-I', os.path.join(HERE, 'listen.py'), '--port', g.a.port, '--out', g.out,
                          '--schedule', os.path.join(HERE, 'listen-schedule.txt')], stdout=subprocess.PIPE, text=True)
    try:
        until(lambda: g.radio.rows[listen.DECODING] >= listen.JS8_FIRST and g.radio.up, 20)
        second = subprocess.run(p.args, capture_output=True, text=True, timeout=20)
        assert second.returncode and 'another listen.py' in second.stderr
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
    assert all(os.stat(g.out + '/' + f).st_mode & 0o077 == 0 for f in ('counts.json', 'hourly.txt', 'daily.txt'))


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
