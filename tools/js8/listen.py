#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The radio listens to JS8 on its own, for days, and this program counts the words. Receive only.

    python3 -I tools/js8/listen.py --port PORT --schedule tools/js8/listen-schedule.txt
    touch ~/.local/state/openpmr/js8-listen/STOP        gives the radio back within a second or two
    python3 -I tools/js8/listen.py --port PORT --restore        after a crash: only puts it back

PORT is best the radio's name under /dev/serial/by-id, which stays the same when it is plugged in again.

Before it listens it reads VOX, the APRS beacon, the CW beacon, KISS TNC and JS8's automatic replies and refuses if one
is on or can't be read, then sets TX lock on and reads it back. guard() checks every frame on its way out: none that can
key passes. A radio found transmitting, whenever that is, is told to stop at once, and the run ends. After that, after a
fault here, and after one of those settings was switched on during the run, TX lock stays on: no later run nor --restore
turns it off, only somebody at the radio. A dial, mode, TX lock or decoder changed at the radio, or control taken back
there, ends the run too: somebody wants the radio. After a lost link it first looks, and touches nothing if anything
changed meanwhile. At the end the dial, mode, decoder and TX lock go back as found; they are kept in found.json until
then, so a crash loses nothing. A key-up that began and ended while the link was down is not seen.

Schedule: one line each, the first that fits wins, and every minute of the week needs one:
    [days] HHMM-HHMM dial submodes      # Mon,Thu 0100-0200 7.078 normal,slow     UTC, dial in MHz, "daily" without days
Two or more submodes take turns of --turn minutes, from the line's start. A turn waits while a message is coming in, for
as long as that takes; a line with another dial waits three minutes at most.

Kept in --out, on this computer only: counts.json (js8_count.py says what), hourly.txt, daily.txt, and with
--keep-messages every message whole (js8_keep.py). Nothing here sends any of it anywhere, and --out can't be inside a git
repository.
Exit: 0 stopped as asked, 1 a fault here, 2 refused or changed at the radio, 3 a key-up, 4 link lost, 5 supply or PA temperature."""
import argparse
import datetime
import fcntl
import json
import os
import re
import select
import signal
import struct
import sys
import termios
import time
import tty

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', 'pmr171')]
import js8_count  # noqa: E402
import js8_keep  # noqa: E402
from pmr171 import oproto  # noqa: E402
from pmr171.transport import Transport  # noqa: E402

T = oproto.T
TX_STATE = 0x34                             # pushed while keyed to a link that takes METERS
USB = 1
ITEM = 0x4000                               # a settings row's item is this + its store id (docs/protocol.md)
TX_LOCK, VOX, APRS_BEACON, KISS, DECODING = (ITEM + n for n in (169, 506, 544, 548, 523))
CW_BEACON = 0x1000 + 31                     # a row with no store id
OFF_ROWS = {VOX: 'VOX', APRS_BEACON: 'the APRS beacon', KISS: 'KISS TNC', CW_BEACON: 'the CW beacon'}
JS8_FIRST = 3                               # the Digital decoding row: 3 JS8 Normal to 6 JS8 Slow
CAPS = 1 << 0 | 1 << 1 | 1 << 10 | oproto.CAP_JS8     # state, meters, settings, JS8
F_TX, F_LOCK, F_VFO = 1, 8, 0x16            # STATE flags; F_VFO: split, VFO B, TX range
HELLO_FIRST = 5                             # ERROR: the radio closes a session after 5 s without a frame
OUT = os.path.expanduser('~/.local/state/openpmr/js8-listen')
BANDS = ((1.8, 2, '160m'), (3.5, 4, '80m'), (5.2, 5.5, '60m'), (7, 7.3, '40m'), (10.1, 10.15, '30m'), (14, 14.35, '20m'),
         (18.068, 18.168, '17m'), (21, 21.45, '15m'), (24.89, 24.99, '12m'), (28, 29.7, '10m'), (50, 54, '6m'),
         (144, 148, '2m'), (420, 450, '70cm'))


class LinkLost(Exception):
    pass


class Refused(Exception):
    """a frame this program never sends"""


class RadioError(Exception):
    pass


class Stop(Exception):
    """The run ends. how: 'clean' puts everything back; 'human' only TX lock; 'keyed' unkeys, and it and 'doubt' put back
    all but TX lock, which stays on for good; 'refused' and 'person' touch nothing."""

    def __init__(self, how, why, code):
        super().__init__(why)
        self.how, self.why, self.code = how, why, code


def band(hz):
    return next((n for lo, hi, n in BANDS if lo * 1e6 <= hz <= hi * 1e6), '%.3f MHz' % (hz / 1e6))


# --- the schedule --------------------------------------------------------------------------------------------------
DAYS = ('mon', 'tue', 'wed', 'thu', 'fri', 'sat', 'sun')


class Schedule:
    def __init__(self, text, turn_min=60):
        self.turn, self.rows = turn_min, []
        for n, line in enumerate(text.splitlines(), 1):
            f = line.split('#')[0].lower().split()
            if not f:
                continue
            try:
                days = range(7) if len(f) == 3 or f[0] == 'daily' else [DAYS.index(d) for d in f[0].split(',')]
                (span, dial, subs) = f[-3:]
                if len(f) not in (3, 4):
                    raise ValueError
                a, b = re.fullmatch(r'(\d{4})-(\d{4})', span).groups()
                lo, hi = (int(x[:2]) * 60 + int(x[2:]) for x in (a, b))
                if int(a[2:]) > 59 or int(b[2:]) > 59 or lo > 1439 or hi > 1440:
                    raise ValueError
                hz = round(float(dial) * 1e6)
                if not 100000 <= hz <= 2000000000:
                    raise ValueError
                self.rows.append((frozenset(days), lo, hi, hz, [oproto.JS8_SUBS.index(s) for s in subs.split(',')]))
            except (ValueError, AttributeError):
                raise SystemExit('schedule line %d: want [days] HHMM-HHMM MHz submodes, such as: Mon 0100-0200 7.078 normal,slow' % n)
        for m in range(7 * 1440):
            if not self.row(m // 1440, m % 1440):
                raise SystemExit('schedule: nothing for %s %02d%02d UTC; end it with a line for 0000-2400' % (DAYS[m // 1440].title(), m % 1440 // 60, m % 60))

    def row(self, day, minute):
        for days, lo, hi, hz, subs in self.rows:
            if lo < hi and day in days and lo <= minute < hi:
                return hz, subs, lo
            if lo >= hi and (day in days and minute >= lo or (day - 1) % 7 in days and minute < hi):   # past midnight
                return hz, subs, lo
        return None

    def at(self, t):
        """(dial Hz, submode) at a UTC time"""
        d = datetime.datetime.fromtimestamp(t, datetime.timezone.utc)
        minute = d.hour * 60 + d.minute
        hz, subs, lo = self.row(d.weekday(), minute)
        return hz, subs[(minute - lo) % 1440 // self.turn % len(subs)]

    def dials(self):
        return list(dict.fromkeys(r[3] for r in self.rows))


# --- the link --------------------------------------------------------------------------------------------------------
class Port(Transport):
    """The radio's USB port, raw and to this program alone, with RTS low: a stock radio can key on RTS (#161)."""

    def __init__(self, path):
        real = os.path.realpath(path)
        if os.environ.get('OPENPMR_TEST') and os.path.exists(real) and not real.startswith('/dev/pts/'):
            raise SystemExit('a test may open a pty only, not ' + real)
        try:
            self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        except OSError as e:
            raise LinkLost(e.strerror)
        try:
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
            if not real.startswith('/dev/pts/'):
                fcntl.ioctl(self.fd, termios.TIOCMBIC, struct.pack('I', termios.TIOCM_RTS))
            tty.setraw(self.fd)
            termios.tcflush(self.fd, termios.TCIFLUSH)
        except (OSError, termios.error) as e:
            os.close(self.fd)
            raise LinkLost('the port does not answer: %s' % e)

    def write(self, data):
        view, end = memoryview(data), time.monotonic() + 2
        while view:
            if time.monotonic() > end:
                raise LinkLost('the port takes no more bytes')
            select.select([], [self.fd], [], 0.5)
            try:
                view = view[os.write(self.fd, view):]
            except BlockingIOError:
                pass
            except OSError as e:
                raise LinkLost(e.strerror)

    def read(self, timeout=0.3):
        if not select.select([self.fd], [], [], timeout)[0]:
            return b''
        try:
            data = os.read(self.fd, 4096)
        except BlockingIOError:
            return b''
        except OSError as e:
            raise LinkLost(e.strerror)
        if not data:
            raise LinkLost('the port closed')
        return data

    def close(self):
        try:
            fcntl.ioctl(self.fd, termios.TIOCNXCL)
        except OSError:
            pass                            # the port is gone
        os.close(self.fd)


def guard(mtype, p, unlock=False):
    """Refused for any frame but those this program needs, checked on its bytes; TX lock off only at the end."""
    if mtype in (T.HELLO, T.BYE, T.PING, T.PONG, T.STATE_GET, T.SET_GET, T.JS8_CTL, T.FT8_CLOCK):
        return
    if mtype == T.CONTROL and p in (b'\0', b'\1') or mtype == T.PTT and p == b'\0':
        return
    if mtype == T.SUBSCRIBE and p[0] in (oproto.Stream.STATE, oproto.Stream.METERS):
        return
    if mtype == T.STATE_SET and not p[0] & ~0x05:                                   # the RX dial and the mode
        return
    if mtype == T.JS8_SEND and p in (b'\0\0\0', b'\4\0\0'):                         # stop, automatic replies off
        return
    if mtype == T.SET_VALUE:
        item, v = struct.unpack('<Hi', p)
        if item == DECODING or item == TX_LOCK and (v == 1 or v == 0 and unlock):
            return
    raise Refused('type 0x%02X with these bytes is never sent by this program' % mtype)


class Session:
    """HELLO to BYE on one open port. Every message goes to `sink` first, so nothing the radio says is missed while a
    request waits for its answer."""

    def __init__(self, port, sink, clock=time.monotonic):
        self.port, self.sink, self.clock = port, sink, clock
        self.dec, self.seq, self.heard, self.unlock, self.open = oproto.Decoder(), 0, clock(), False, False

    def send(self, mtype, **fields):
        self.seq = self.seq + 1 & 0xFF
        p = oproto.encode_payload(mtype, fields)
        guard(mtype, p, self.unlock)
        self.port.write(oproto.frame(mtype, self.seq, p))
        return self.seq

    def pump(self, timeout=0.25):
        out, now = [], self.clock
        for mtype, seq, p in self.dec.feed(self.port.read(timeout), int(now() * 1000)):
            if mtype != T.ERROR:
                self.heard = now()
            try:
                f = {} if mtype == TX_STATE else oproto.decode_payload(mtype, p)
            except (ValueError, struct.error):
                continue                    # a message this client doesn't know
            if mtype == T.HELLO_ACK:
                self.open = True
                f['release'] = p[12:12 + p[11]].decode('ascii', 'replace') if len(p) > 12 else 'not given'
            if mtype == T.ERROR and f['code'] == HELLO_FIRST and self.open:
                raise LinkLost('the radio had closed the session')
            if mtype == T.PING:
                self.send(T.PONG, token=f['token'])
            out.append((mtype, f))
        for mtype, f in out:
            self.sink(mtype, f)
        return out

    def request(self, mtype, reply, ok=lambda f: True, timeout=4.0, **fields):
        seq, end = self.send(mtype, **fields), self.clock() + timeout
        while self.clock() < end:
            for m, f in self.pump(0.1):
                if m == reply and ok(f):
                    return f
                if m == T.ERROR and f['about_seq'] == seq and f['about_type'] == mtype:
                    raise RadioError('ERROR %d to %s' % (f['code'], T(mtype).name))
        raise LinkLost('no answer to %s' % T(mtype).name)

    def setting(self, item, value=None):
        f = self.request(*((T.SET_GET, T.SETTING) if value is None else (T.SET_VALUE, T.SETTING)),
                         ok=lambda f: f['item'] == item, item=item, **({} if value is None else {'value': value}))
        if not f['flags'] & 1:
            raise RadioError('row 0x%04X has no value' % item)
        return f['value']


# --- the run ----------------------------------------------------------------------------------------------------------
class Runner:
    HOUR, SAVE, POLL, SILENT, RETRY, SETTLE, LOW_FOR, CHECK = 3600, 300, 2, 10, 10, 3, 60, 60
    GAP = 2.5                               # slots: a message's next frame may be lost, as the radio joins them
    LINE_HOLD, FINISH_FOR = 180, 60

    def __init__(self, a, schedule, counts, now=time.time, clock=time.monotonic):
        self.a, self.sch, self.counts, self.now, self.clock = a, schedule, counts, now, clock
        self.found_path, self.stop_path = os.path.join(a.out, 'found.json'), os.path.join(a.out, 'STOP')
        self.found = None
        if os.path.exists(self.found_path):
            with open(self.found_path) as f:
                self.found = json.load(f)
        self.s = None
        self.state, self.meters, self.js8_tx, self.access = None, None, None, None
        self.armed = self.killed = self.tried = False      # armed: TX lock read back on, so any change to it is news
        self.unkeying = self.looked = False
        self.ours = {}                      # what this program set, or is setting: a list for each of dial, mode, decoder
        self.left = None                    # the last STATE since the last tune
        self.tuned = self.cur = self.due = None
        self.bands = []
        self.keep = js8_keep.Keeper(a.out, a.keep_free * 1e9, self.say) if a.keep_messages else None
        self.new_hour()

    def new_hour(self):
        self.volts, self.temps, self.drops, self.blocked, self.base = [], [], 0, 0, dict(self.counts.total)
        self.hour_s = 0.0

    def say(self, text, file=None):
        line = time.strftime('%Y-%m-%d %H:%M:%S ', time.gmtime(self.now())) + text
        try:                                # a full disk ends no run
            print(line, flush=True)
            if file:
                with open(os.path.join(self.a.out, file), 'a') as f:
                    f.write(line + '\n')
        except OSError:
            pass

    def save(self):
        try:
            self.counts.save()
        except OSError as e:
            self.say('the counts are not saved: %s' % e.strerror)

    def on_air(self, how):
        if not self.unkeying:
            raise Stop('keyed', 'the radio was transmitting or about to (%s)' % how, 3)

    # every message from the radio
    def sink(self, m, f):
        if m == T.STATE:
            self.state = f
            if f['flags'] & F_TX:
                self.on_air('STATE')
            if self.armed:
                if not f['flags'] & F_LOCK:
                    raise Stop('human', 'TX lock was turned off at the radio', 2)
                if self.tuned and (f['rx_hz'], f['mode']) != self.tuned:
                    raise Stop('human', 'the dial or mode was changed at the radio', 2)
                if self.tuned:
                    self.left = f
        elif m == T.METERS:
            self.meters = f
            if self.armed:
                self.volts.append((self.clock(), f['battery_mv'] / 1000))
                self.temps.append((self.clock(), f['pa_temp_x10'] / 10))
        elif m == T.ACCESS:
            self.access = f
            if self.armed and f['access'] != 2:
                if f['reason'] == 4:
                    raise LinkLost('the radio dropped the link')
                raise Stop('human', 'control was taken back at the radio (reason %d)' % f['reason'], 2)
        elif m == T.JS8_TX:
            self.js8_tx = f
            if f['run']:
                self.on_air('JS8')
            if self.armed and f['flags'] >> 1:
                raise Stop('doubt', "JS8's automatic replies were turned on", 2)
        elif m == TX_STATE or m == T.PTT_STATE and f['on'] or m == T.FT8_TX and f['run']:
            self.on_air('TX_STATE' if m == TX_STATE else T(m).name)
        elif not self.armed:
            return
        elif m == T.PTT_STATE and f['reason'] == 1:
            self.blocked += 1               # something asked for TX and the radio refused it
        elif m == T.SETTING and f['flags'] & 1:
            if f['item'] == TX_LOCK and not f['value']:
                raise Stop('human', 'TX lock was turned off at the radio', 2)
            if f['item'] in OFF_ROWS and f['value']:
                raise Stop('doubt', '%s was turned on at the radio' % OFF_ROWS[f['item']], 2)
        elif m in (T.JS8_LIST, T.JS8_MSG) and self.cur and f['sub'] == self.cur[1]:
            self.counts.last = [], None
            try:
                if m == T.JS8_LIST:
                    self.counts.frames(*self.key(), f, self.clock())
                else:
                    self.counts.message(*self.key(), f)
            except Exception as e:          # one odd message doesn't end the run; its text isn't printed
                self.counts.note(*self.key(), 'not_counted')
                self.say('a message not counted: %s, line %d' % (type(e).__name__, e.__traceback__.tb_next.tb_lineno))

            if self.keep and m == T.JS8_MSG:
                frames, text = self.counts.last
                t = time.gmtime(self.now())
                if not self.keep.add(time.strftime('%Y-%m-%d', t), {
                        'utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', t), 'dial': self.cur[0], 'submode': oproto.JS8_SUBS[f['sub']],
                        'hz': f['hz'], 'snr': f['snr'], 'slot': f['slot'], 'from': f['from'], 'to': f['to'], 'grid': f['grid'],
                        'cmd': f['cmd'], 'num': f['num'], 'flags': f['flags'], 'text': text, 'radio_text': f['text'],
                        'frames': frames, 'release': self.release}):        # a frame: slot, Hz, SNR, flag bits, 12 characters
                    self.counts.note(*self.key(), 'messages_not_kept')

    def key(self):
        t = time.gmtime(self.now())
        return '%s %02d' % (band(self.cur[0]), t.tm_hour), time.strftime('%Y-%m-%d', t)

    def asked_to_stop(self):
        if self.killed or os.path.exists(self.stop_path):
            raise Stop('clean', 'stopped by a signal' if self.killed else 'the STOP file is there', 0)

    def wait(self, secs, until=lambda: False):
        end = self.clock() + secs
        while not until() and self.clock() < end:
            self.s.pump(0.1)
        return until()

    # the start of a session
    def connect(self):
        self.armed, self.looked, self.tuned, self.cur = False, False, None, None
        self.state = self.js8_tx = self.access = self.meters = None
        self.s = Session(Port(self.a.port), self.sink, self.clock)
        self.counts.joiner.clear()
        ack = self.s.request(T.HELLO, T.HELLO_ACK, major=1, minor=6, max_payload=1024, name='js8-listen')
        self.release = ack['release']
        self.s.request(T.STATE_GET, T.STATE)                # sink() ends the run if it is transmitting
        if ack['caps'] & CAPS != CAPS:
            raise Stop('refused', 'this radio has no JS8, meters or settings on its link', 2)
        self.can_send = bool(ack['caps'] & oproto.CAP_JS8_TX)

    def take_control(self):
        self.s.request(T.CONTROL, T.ACCESS, want=1)
        end = self.clock() + 40             # the radio may ask the person at it
        while self.access['access'] == 1 and self.clock() < end:
            self.s.send(T.PING, token=0)
            self.wait(1.5, lambda: self.access['access'] != 1)
        if self.access['access'] != 2:
            raise Stop('refused', 'the radio gave no control (access %(access)d, reason %(reason)d): set USB control to Allow' % self.access, 2)

    def may_key(self):
        """what on the radio may key by itself, '' for nothing; reading needs no control"""
        for item, name in OFF_ROWS.items():
            try:
                if self.s.setting(item):
                    return '%s is on' % name
            except RadioError as e:
                return '%s can not be read (%s)' % (name, e)
        if self.can_send:
            self.wait(self.SETTLE, lambda: self.js8_tx)     # pushed after HELLO; an older radio doesn't say what it holds
            if self.js8_tx and self.js8_tx['flags'] >> 1:
                return "JS8's automatic replies are on"
        return ''

    def changed(self):
        """what at the radio isn't as this program left it, '' when all is; reads only"""
        st, was = self.state, self.left
        for k, name in (('rx_hz', 'the dial'), ('mode', 'the mode')):
            if st[k] not in self.ours[k]:
                return name
        if was and (st['flags'] ^ was['flags']) & F_VFO or was and any(st.get(k) != v for k, v in was.items() if k not in ('flags', 'rx_hz', 'tx_hz', 'mode')):
            return 'the filter width or another setting of the VFO'
        if self.decoder() not in (None, *self.ours['decoding']):
            return 'the decoder'
        return '' if self.setting_or_0(TX_LOCK) == 1 else 'TX lock'

    def decoder(self):
        """the Digital decoding row, None on a radio that doesn't list it: it is on no page since decoders-mode, and
        the link then answers ERROR 3 (seen on the radio, 23 Dec 2026)"""
        try:
            return self.s.setting(DECODING)
        except RadioError as e:
            if 'ERROR 3 ' in str(e):
                return None
            raise

    def setting_or_0(self, item):
        try:
            return self.s.setting(item)
        except RadioError:
            return 0

    def look(self):
        """Before anything is touched: is the radio as this program left it, after a lost link or a crash?"""
        what = self.changed() if self.ours else ''
        if what and self.tried:
            raise Stop('person', '%s was changed at the radio while the link was down: somebody has the radio' % what, 2)
        if what:
            self.say('%s was changed since the run that ended early: this run puts back what it finds now, and leaves TX lock on if it is on now' % what)
            self.found, self.ours = None, {}
        self.looked = True

    def quiet(self):
        """Nothing on the radio may key by itself; read before anything is changed."""
        why = self.may_key()
        if why:
            raise Stop('refused', '%s: turn it off first' % why, 2)

    def write_found(self):
        self.found['last'] = self.ours
        with open(self.found_path + '.new', 'w') as f:
            json.dump(self.found, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(self.found_path + '.new', self.found_path)

    def aim(self, dials=(), subs=()):
        """what is about to be set counts as this program's from here on, also if the link drops half-way"""
        self.ours = {'rx_hz': self.ours['rx_hz'] + list(dials), 'mode': self.ours['mode'] + [USB],
                     'decoding': self.ours['decoding'] + [JS8_FIRST + x for x in subs]}
        self.write_found()

    def lock(self):
        f = self.s.request(T.JS8_SEND, T.JS8_TX, action=4, value=0, text='') if self.can_send else None
        if f and f['flags'] >> 1:           # an older radio doesn't say what it holds, so off is also sent
            raise Stop('refused', "JS8's automatic replies stay on", 2)
        new = self.found is None
        if new:
            st = self.state
            self.found = {'rx_hz': st['rx_hz'], 'mode': st['mode'], 'decoding': self.setting_or_0(DECODING), 'tx_lock': self.s.setting(TX_LOCK)}
        if not self.ours:
            self.ours = {k: [self.found[k]] for k in ('rx_hz', 'mode', 'decoding')}
        try:
            self.write_found()
        except OSError as e:
            self.found = None if new else self.found
            raise Stop('refused', 'found.json can not be written: %s' % e.strerror, 2)
        on = False
        try:
            self.s.setting(TX_LOCK, 1)
            on = self.s.setting(TX_LOCK) == 1
        except RadioError as e:
            why = 'TX lock can not be set (%s)' % e
        else:
            end = self.clock() + self.SETTLE
            while on and not self.state['flags'] & F_LOCK and self.clock() < end:
                self.s.request(T.STATE_GET, T.STATE)
            why = 'TX lock did not go on: read back %s, STATE flags 0x%02X' % ('on' if on else 'off', self.state['flags'])
        if not on or not self.state['flags'] & F_LOCK:
            if new and not on:
                self.forget()               # nothing was changed
            raise Stop('refused', why, 2)
        self.armed = True

    def forget(self):
        os.remove(self.found_path)
        self.found = None

    def set_dial(self, hz, mode):
        self.tuned = None
        self.s.request(T.STATE_SET, T.STATE, mask=0x05, rx_hz=hz, mode=mode)
        want = (hz, 2 if mode == 3 else mode)               # CW reverse reads back as CW
        end = self.clock() + self.SETTLE
        while (self.state['rx_hz'], self.state['mode']) != want:
            if self.clock() > end:
                return False
            self.s.request(T.STATE_GET, T.STATE)
        return True

    def tune(self, want):
        hz, sub = want
        self.left = None
        self.aim([hz], [sub])
        if not self.set_dial(hz, USB):
            raise Stop('clean', 'the radio does not tune to %.4f MHz USB' % (hz / 1e6), 2)
        if self.s.request(T.JS8_CTL, T.JS8_CTL, mode=sub + 1, offset_ms=0)['mode'] != sub + 1:
            raise Stop('clean', 'JS8 did not start', 2)
        self.ours = {'rx_hz': [hz], 'mode': [USB], 'decoding': [JS8_FIRST + sub]}
        self.write_found()
        self.tuned, self.cur, self.due = (hz, USB), want, None
        self.bands = sorted({*self.bands, band(hz)})
        self.counts.joiner.clear()
        self.say('listening on %.4f MHz, JS8 %s' % (hz / 1e6, oproto.JS8_SUBS[sub]))

    def setup(self):
        self.connect()
        self.look()
        self.quiet()
        self.take_control()
        self.lock()
        away = self.counts.radio(self.release)
        if away:
            self.say('another release on the radio: its counts start anew, the ones before are in %s' % os.path.basename(away))
        for stream in (oproto.Stream.STATE, oproto.Stream.METERS):
            self.s.request(T.SUBSCRIBE, T.SUBSCRIBED, stream=stream, rate=1, points=0)
        if not self.tried:                  # a dial the radio can't take shows now, not in two days
            self.aim(self.sch.dials())
            for hz in self.sch.dials():
                if not self.set_dial(hz, USB):
                    raise Stop('clean', 'the schedule\'s %.4f MHz USB: the radio does not tune there' % (hz / 1e6), 2)
            self.tried = True
        self.set_clock()

    def set_clock(self):
        self.s.request(T.FT8_CLOCK, T.FT8_STATE, utc_ms=int(self.now() * 1000) % js8_count.DAY_MS)

    # the hours
    def limits(self):
        """a supply too low or a PA too hot for a whole minute: one bad reading ends nothing"""
        t = self.clock()
        for got, bad, name in ((self.volts, lambda v: 0 < v < self.a.min_volts, 'the supply is under %.1f V' % self.a.min_volts),
                               (self.temps, lambda v: v >= self.a.max_temp, 'the PA is at %.0f C or more' % self.a.max_temp)):
            last = [v for at, v in got if at > t - self.LOW_FOR]
            if got and got[0][0] <= t - self.LOW_FOR and last and all(map(bad, last)):
                raise Stop('clean', name, 5)

    def check(self):
        """each minute: a change at the radio that no push told of"""
        for item in (TX_LOCK, *OFF_ROWS):
            self.s.setting(item)            # sink() stops the run on a value it shouldn't have
        if self.decoder() not in (None, JS8_FIRST + self.cur[1]):
            raise Stop('human', 'the decoder was changed at the radio', 2)

    def hourly(self):
        self.check()
        self.set_clock()
        if self.keep:
            self.keep.look_again()
        self.hour_line()
        self.new_hour()

    def hour_line(self):
        n = {k: self.counts.total.get(k, 0) - self.base.get(k, 0) for k in ('frames', 'messages', 'words', 'words_shown_as_?')}
        v, c = [x for _, x in self.volts if x], [x for _, x in self.temps if x]
        self.say('%d min: supply %s, PA %s, %d frames, %d messages, %d words, %d shown as "?", %d link drops, %d key-ups refused%s' % (
            self.hour_s // 60, '%.1f-%.1f V' % (min(v), max(v)) if v else 'not known', '%.0f C at most' % max(c) if c else 'not known',
            n['frames'], n['messages'], n['words'], n['words_shown_as_?'], self.drops, self.blocked,
            '' if n['frames'] else '; NOTHING DECODED'), 'hourly.txt')

    def day_line(self, day):
        d = self.counts.d['days'].get(day, {})
        words, q = d.get('words', 0), d.get('words_shown_as_?', 0)
        self.say('%s: %.1f h listened, %d frames, %d messages, %d words, %.1f %% shown as "?", %d different words so far' % (
            day, d.get('seconds', 0) / 3600, d.get('frames', 0), d.get('messages', 0), words, 100 * q / words if words else 0,
            len(self.counts.d['words'])), 'daily.txt')

    def hold(self, want):
        """the next turn waits for a message still coming in; a line with another dial (a net's start) only a while"""
        t = self.clock()
        self.due = self.due or t
        if not self.counts.joiner.busy(t, self.GAP):
            return False
        if want[0] == self.cur[0] or t - self.due < self.LINE_HOLD:
            return True
        self.counts.note(*self.key(), 'messages_cut_by_the_schedule')
        return False

    def listen(self):
        t = self.clock()
        poll, save, check, last = t, t + self.SAVE, t + self.CHECK, t
        while True:
            self.asked_to_stop()
            t, day = self.clock(), time.strftime('%Y-%m-%d', time.gmtime(self.now()))
            if day != self.day:
                self.day_line(self.day)
                self.day = day
            want = self.sch.at(self.now())
            if want == self.cur:
                self.due = None
            elif not self.cur or not self.hold(want):
                self.tune(want)
            if t >= poll:
                self.s.send(T.STATE_GET)    # keeps the session, and reads TX and TX lock
                poll = t + self.POLL
            if t - self.s.heard > self.SILENT:
                raise LinkLost('nothing from the radio for %d s' % self.SILENT)
            self.s.pump()
            self.limits()
            t = self.clock()
            if t - last < 5:                # longer: this computer stalled, and the radio closed the session
                self.counts.note(*self.key(), 'seconds', round(t - last, 3))
            self.hour_s, last = self.hour_s + t - last, t
            if t >= check:
                self.check()
                check = t + self.CHECK
            if self.hour_s >= self.HOUR:
                self.hourly()
            if t >= save:
                self.save()
                save = t + self.SAVE

    # the end
    def close(self):
        if self.s:
            self.s.port.close()
            self.s = None

    def unkey(self):
        """told to stop until it does, ten seconds at most"""
        end = self.clock() + 10
        while True:
            self.s.send(T.PTT, on=0)        # neither needs control
            self.s.send(T.JS8_SEND, action=0, value=0, text='')
            if not self.s.request(T.STATE_GET, T.STATE)['flags'] & F_TX and not (self.js8_tx and self.js8_tx['run']):
                return True
            if self.clock() > end:
                return False
            self.wait(0.3)

    def never_unlock(self, why):
        """TX lock stays on for good: this run, a later one and --restore all go by found.json"""
        if self.found and not self.found['tx_lock']:
            self.found.update(tx_lock=1, lock_why=why)
            try:
                self.write_found()
            except OSError:
                pass                        # this run still holds it

    def put_back(self, stop):
        """'' when the radio is as found, else what isn't"""
        how, self.armed, self.tuned = stop.how, False, None
        if how == 'keyed' and self.s:
            self.unkeying = True            # the unkey goes out before anything else
            try:
                if not self.unkey():
                    return 'THE RADIO IS STILL KEYED: unkey it or switch it off'
            finally:
                self.never_unlock(stop.why)
        if how in ('keyed', 'doubt'):
            self.never_unlock(stop.why)
        f = self.found
        if not self.s:
            return 'the link is down: TX lock is still on, and the dial and mode are not put back' if f else ''
        if f is None:
            return 'it was told to stop transmitting; nothing else was changed' if how == 'keyed' else ''
        if how in ('refused', 'person'):
            return 'nothing was touched, TX lock and the dial are as they are now'
        self.s.request(T.STATE_GET, T.STATE)        # sink() raises on TX
        if how != 'human' and not (self.access and self.access['access'] == 2):
            self.take_control()
        if not self.access or self.access['access'] != 2:
            return 'control is gone: TX lock is still on'
        what = '' if self.looked or not self.ours else self.changed()
        if how in ('keyed', 'doubt') and self.s.setting(TX_LOCK, 1) != 1:
            return 'TX LOCK DOES NOT STAY ON: turn it on at the radio'
        if what:
            return '%s was changed at the radio, so nothing is put back' % what
        if how != 'human':
            self.s.request(T.JS8_CTL, T.JS8_CTL, mode=0, offset_ms=0)
            ok = self.set_dial(f['rx_hz'], f['mode'])
            if f['decoding']:
                ok = self.s.setting(DECODING, f['decoding']) == f['decoding'] and ok
            if not ok:
                return 'the dial, mode or decoder did not go back; TX lock is still on'
        if self.s.request(T.STATE_GET, T.STATE)['flags'] & F_TX:
            return 'THE RADIO IS KEYED AGAIN: unkey it or switch it off'
        why = '' if f['tx_lock'] else self.may_key()
        if why:
            self.never_unlock(why)
        if f['tx_lock']:
            self.forget()
            return 'TX lock is left on (%s): look at the radio, then turn it off there' % f['lock_why'] if f.get('lock_why') else ''
        self.s.unlock = True
        if self.s.setting(TX_LOCK, 0) != 0:
            return 'TX lock is still on'
        self.forget()
        return ''

    def finish(self, stop):
        end = self.clock() + self.FINISH_FOR
        again = False
        while True:
            try:
                if again and not self.s:
                    self.connect()
                left = self.put_back(stop)
                break
            except Stop as e:
                if e.how != 'keyed':
                    left = e.why
                    break
                stop = e                    # it keyed while it was being put back
            except (LinkLost, RadioError) as e:             # a key-up can knock USB out: back for the unkey
                left, again = 'not all put back (%s); TX lock may still be on' % e, True
                if isinstance(e, LinkLost):
                    self.close()
                if self.clock() > end:
                    break
                time.sleep(min(1, self.RETRY))
        try:
            if self.s:
                self.s.send(T.CONTROL, want=0)
                self.s.send(T.BYE)
        except LinkLost:
            pass
        self.close()
        text = 'The radio is as found.' if stop.how != 'human' else 'The dial and mode are as they were left at the radio, TX lock as found.'
        if left:
            text = 'NOT AS FOUND: %s.%s' % (left, ' --restore puts back the rest' if self.found else '')
        if self.bands:
            text += ' The last dial of %s is now the schedule\'s.' % ' and '.join(self.bands)
        self.say('ended: %s. %s' % (stop.why, text), 'hourly.txt')
        if left:
            return stop.code or 4
        if stop.code == 0 and os.path.exists(self.stop_path):
            os.remove(self.stop_path)       # it has done its work: the next run starts without it
        return stop.code

    def run(self):
        self.day = time.strftime('%Y-%m-%d', time.gmtime(self.now()))
        first, lost_at, retry = True, None, 0
        self.ours = (self.found or {}).get('last') or {}
        while True:
            try:
                if self.a.restore or os.path.exists(self.stop_path):
                    if self.found:
                        self.connect()
                        self.looked = True  # asked for: whatever the dial is now
                    raise Stop('clean', ('only putting the radio back%s' if self.found else 'no earlier run left anything to put back%s') % ('' if self.a.restore else ', the STOP file was there: start again'), 0)
                self.asked_to_stop()
                self.setup()
                if lost_at is not None:
                    self.say('the link is back')
                first, lost_at = False, None
                self.listen()
            except (LinkLost, RadioError) as e:
                self.close()
                self.armed = False
                if first:
                    stop = Stop('clean', 'the radio does not answer on %s: %s' % (self.a.port, e), 4)
                    break
                if lost_at is None:
                    lost_at, self.drops, retry = self.clock(), self.drops + 1, min(1, self.RETRY)
                    self.say('the link dropped (%s); TX lock stays on in the radio, trying again' % e)
                    self.save()
                if self.clock() - lost_at > self.a.lost_hours * 3600:
                    stop = Stop('clean', 'the link was down for %g hours' % self.a.lost_hours, 4)
                    break
                try:
                    end, retry = self.clock() + retry, self.RETRY       # at once the first time: a closed session
                    while self.clock() < end:
                        self.asked_to_stop()
                        time.sleep(0.1)
                except Stop as e2:
                    stop = e2
                    break
            except Stop as e:
                stop = e
                break
            except Exception as e:          # a fault here still gives the radio back
                tb = e.__traceback__
                while tb.tb_next:
                    tb = tb.tb_next
                stop = Stop('doubt', 'a fault in this program: %s, %s line %d' % (
                    type(e).__name__, os.path.basename(tb.tb_frame.f_code.co_filename), tb.tb_lineno), 1)
                break
        code = self.finish(stop)            # the radio first, then the files
        if self.hour_s:
            self.hour_line()
            self.day_line(self.day)
        self.save()
        if self.keep:
            self.keep.close()
        return code


def in_repository(path):
    path = os.path.realpath(path)
    while path != os.path.dirname(path):
        if os.path.exists(os.path.join(path, '.git')):
            return True
        path = os.path.dirname(path)
    return False


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--port', required=True)
    p.add_argument('--schedule')
    p.add_argument('--out', default=OUT)
    p.add_argument('--turn', type=int, default=60, help='minutes for each submode of a line with more than one (60)')
    p.add_argument('--lost-hours', type=float, default=24, help='give up when the link stays down this long (24)')
    p.add_argument('--min-volts', type=float, default=11.5, help='stop when the supply is under this for a minute (11.5)')
    p.add_argument('--max-temp', type=float, default=50, help='stop when the PA is this hot for a minute (50 C)')
    p.add_argument('--keep-messages', action='store_true', help='keep every message whole, on this computer (off)')
    p.add_argument('--keep-free', type=float, default=5, help='keep none while fewer GB than this are free (5)')
    p.add_argument('--restore', action='store_true', help='only put the radio back as the last run found it')
    a = p.parse_args(argv)
    if not a.restore and not a.schedule:
        p.error('--schedule is needed')
    if a.turn < 1:
        p.error('--turn is 1 or more')
    if in_repository(a.out):
        raise SystemExit('--out is inside a git repository: what is heard never goes in one')
    sch = None
    if a.schedule:
        with open(a.schedule) as f:
            sch = Schedule(f.read(), a.turn)
    os.umask(0o077)
    os.makedirs(a.out, exist_ok=True)
    one = open(os.path.join(a.out, 'lock'), 'w')
    try:
        fcntl.flock(one, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise SystemExit('another listen.py is running with ' + a.out)
    r = Runner(a, sch, js8_count.Counts(os.path.join(a.out, 'counts.json'), *js8_count.load()))
    for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(sig, lambda *_: setattr(r, 'killed', True))
    return r.run()


if __name__ == '__main__':
    sys.exit(main())
