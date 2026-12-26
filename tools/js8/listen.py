#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The radio listens to JS8 on its own, for days, and this program counts the words. Receive only.

    python3 -I tools/js8/listen.py --port PORT --schedule tools/js8/listen-schedule.txt
    touch ~/.local/state/openpmr/js8-listen/STOP        gives the radio back within a second or two
    python3 -I tools/js8/listen.py --port PORT --restore        after a crash: only puts it back. As a service, first
                                      systemctl --user stop js8-listen, or it takes the radio again 30 seconds later
    python3 -I tools/js8/listen.py --status        what the radio's state is, what to do, and the counts so far

PORT is best the radio's name under /dev/serial/by-id, which stays the same when it is plugged in again.

Before it listens it reads VOX, the APRS, CW and WSPR beacons, KISS TNC and JS8's automatic replies and refuses if one
is on or can't be read, then sets TX lock on and reads it back. guard() checks every frame on its way out: none that can
key passes. A radio found transmitting, whenever that is, is told to stop at once, and the run ends. After that, after a
fault here, and after one of those settings was switched on during the run, TX lock stays on: no later run nor --restore
turns it off, only somebody at the radio.

Somebody at the radio ends the run for good, and the last line says by what: the dial, mode, decoder, TX lock, filter,
split, VFO, RIT, XIT, power step, volume or any other setting changed there, control taken back (LEFT), a dark screen
lit, or the radio switched off and on (or its power lost). A key that changes nothing the link shows, on a radio whose
screen stays lit, is not seen. The clock's rows, which the radio pushes as the time goes, are no person. A radio that restarted by itself (a fault, the watchdog) is taken up again. After a lost
link it first looks, and touches nothing if somebody was there meanwhile; a radio whose firmware can't say whether it
was switched off ends the run then.

At the end the dial, mode, decoder and TX lock go back as found; they are kept in found.json until then, so a crash loses
nothing. A key-up that began and ended while the link was down is not seen. The unkey ends what a link, JS8 or APRS
sends; TX from the radio's own PTT ends only there, and the run says so. The last line it prints, and --status at any
time, say in plain words what the radio's state is, with TX lock, and what to do.

Schedule: one line each, the first that fits wins, and every minute of the week needs one:
    [days] HHMM-HHMM dial submodes      # Mon,Thu 0100-0200 7.078 normal,slow     UTC, dial in MHz, "daily" without days
Two or more submodes take turns of --turn minutes, from the line's start. A turn waits while a message is coming in, for
as long as that takes; a line with another dial waits three minutes at most. A radio that hears all speeds at once sends
them all whatever the turn is, and all are counted (counts.json, heard_speed) and kept.

With --until 2026-12-26T13:00 (UTC) the run ends by itself then, as with the STOP file.

Kept in --out, on this computer only: counts.json (js8_count.py says what), hourly.txt, daily.txt, and with
--keep-messages every message whole (js8_keep.py). Nothing here sends any of it anywhere, and --out can't be inside a git
repository.

For days, as a user service: -p Restart=on-failure -p "RestartPreventExitStatus=2 3 4 5" -p TimeoutStopSec=150, with
--unattended, and under systemd-inhibit --what=sleep:handle-lid-switch, or closing the lid suspends the computer.
The exit codes are in EXITS, and --help lists them: only a fault in this program starts it again."""
import argparse
import datetime
import fcntl
import glob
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
WSPR_STATE, CAP2_WSPR = 0xDB, 1 << 6        # the radio's own WSPR beacon: pushed after HELLO, on taking control and on a change
USB = 1
ITEM = 0x4000                               # a settings row's item is this + its store id (docs/protocol.md)
TX_LOCK, VOX, APRS_BEACON, KISS, DECODING = (ITEM + n for n in (169, 506, 544, 548, 523))
CW_BEACON = 0x1000 + 31                     # a row with no store id
OFF_ROWS = {VOX: 'VOX', APRS_BEACON: 'the APRS beacon', KISS: 'KISS TNC', CW_BEACON: 'the CW beacon'}
CLOCK_ROWS = tuple(0x1000 + n for n in (27, 28, 29))      # Time: hour, minute, second: pushed as the clock runs
TRIPS = (33, 34, 35, 40, 43, 44, 47, 67, 69)        # PTT_STATE's third byte when a protection or a limit ended a key-up; the
                                            # others, 62 to 65 (the tuner's relays, a channel with TX off) too, keyed nothing
JS8_FIRST = 3                               # the Digital decoding row: 3 JS8 Normal to 6 JS8 Slow
CAPS = 1 << 0 | 1 << 1 | 1 << 10 | oproto.CAP_JS8     # state, meters, settings, JS8
F_TX, F_LOCK = 1, 8                         # STATE flags
BAD_VALUE, NO_CONTROL, HELLO_FIRST, BUSY = 3, 4, 5, 7      # ERROR codes; 5: the radio closes a session after 5 s without a frame
ERRORS = {BAD_VALUE: 'it has no such row or value', NO_CONTROL: 'this link has no control', BUSY: 'it is busy, transmitting or in use by another link'}
FT8_MODES = (0, 1, 2, oproto.FT8_OLIVIA)    # the decoders FT8_CTL takes; JS8_CTL takes JS8's four, nothing takes WSPR
DARK, DIAG_MAGIC = 13, 0x44494147            # DIAG section 0: the word with the screen's dark bit (8); word 10 says the words hold
FAULTED, WATCHDOG, RESCUED = 1, 2, 3        # its last word: how the start before ended, 0 the power or somebody
DONE, FAULT, PERSON, KEYED, LINK, SUPPLY = range(6)
EXITS = {                                   # every exit code: is the service to start again after it, and what it means
    DONE: (False, 'stopped as asked'),
    FAULT: (True, 'a fault in this program, and nobody seen at the radio'),
    PERSON: (False, 'refused, or somebody used the radio'),
    KEYED: (False, 'the radio transmitted'),
    LINK: (False, 'the link was lost, or not all was put back'),
    SUPPLY: (False, 'the supply was too low or the PA too hot'),
}
OUT = os.path.expanduser('~/.local/state/openpmr/js8-listen')
BANDS = ((1.8, 2, '160m'), (3.5, 4, '80m'), (5.2, 5.5, '60m'), (7, 7.3, '40m'), (10.1, 10.15, '30m'), (14, 14.35, '20m'),
         (18.068, 18.168, '17m'), (21, 21.45, '15m'), (24.89, 24.99, '12m'), (28, 29.7, '10m'), (50, 54, '6m'),
         (144, 148, '2m'), (420, 450, '70cm'))


class LinkLost(Exception):
    pass


class Refused(Exception):
    """a frame this program never sends"""


class RadioError(Exception):
    """the radio's ERROR to one request: an answer, so the link is there"""

    def __init__(self, text, code=0):
        super().__init__(text)
        self.code = code


class Stop(Exception):
    """The run ends. how: 'clean' puts everything back; 'human' only TX lock; 'keyed' unkeys, and it and 'doubt' put back
    all but TX lock, which stays on for good; 'refused' and 'person' touch nothing."""

    def __init__(self, how, why, code):
        super().__init__(why)
        self.how, self.why, self.code = how, why, code


def boot_id():
    try:
        with open('/proc/sys/kernel/random/boot_id') as f:
            return f.read().strip()
    except OSError:
        return ''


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
    if mtype == T.CONTROL and p in (b'\0', b'\1') or mtype == T.PTT and p == b'\0' or mtype == T.DIAG_GET and p == b'\0\0':
        return
    if mtype == T.SUBSCRIBE and p[0] in (oproto.Stream.STATE, oproto.Stream.METERS):
        return
    if mtype == T.FT8_CTL and p[0] in FT8_MODES:                                    # which decoder listens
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


def wspr(p):
    """WSPR_STATE's first bytes: run is 0 off, 1 waiting for its slot, 2 keying, 3 on the air"""
    run, flags, every = struct.unpack_from('<BBB', p)
    return {'run': run, 'on': bool(run or flags & 1 or every)}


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
                f = {} if mtype == TX_STATE else wspr(p) if mtype == WSPR_STATE else oproto.decode_payload(mtype, p)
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
                    raise RadioError('ERROR %d to %s%s' % (f['code'], T(mtype).name, ': ' + ERRORS[f['code']] if f['code'] in ERRORS else ''), f['code'])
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
    LINE_HOLD, FINISH_FOR, UNKEY_FOR = 180, 60, 10
    OWN = 5                                 # what the radio changes within this of a request is that request's doing
    UP_SLACK, PC_SLACK = 5, 30              # the radio's uptime against this computer's clock; after a restart of the computer

    def __init__(self, a, schedule, counts, now=time.time, clock=time.monotonic):
        self.a, self.sch, self.counts, self.now, self.clock = a, schedule, counts, now, clock
        self.found_path, self.stop_path = os.path.join(a.out, 'found.json'), os.path.join(a.out, 'STOP')
        self.found = None
        if os.path.exists(self.found_path):
            try:
                with open(self.found_path) as f:
                    self.found = json.load(f)
                self.found['rx_hz'], self.found['mode'], self.found['tx_lock'], self.found['decoding']
            except (OSError, ValueError, KeyError, TypeError) as e:
                raise SystemExit('ended: %s can not be read (%s), so what the radio was set to is not known. TX lock may be on. To do: look at the '
                                 'dial, the mode and TX lock at the radio, then delete that file.' % (self.found_path, type(e).__name__))
        self.s = None
        self.state, self.meters, self.js8_tx, self.access, self.wspr = None, None, None, None, None
        self.armed = self.killed = self.tried = False      # armed: TX lock read back on, so any change to it is news
        self.unkeying = self.looked = self.asked = self.ending = self.taken = self.unsaved = self.touched = self.on_the_air = False
        self.lock_now = None                # TX lock as last read, None before
        self.lock_why, self.carry, self.notes, self.said = '', {}, [], set()
        self.at = self.decoder_now = None   # the dial and mode as last set or first read, FT8_STATE's decoder
        self.refusals, self.retune_at, self.status_text = 0, 0, ''
        self.ours = {}                      # what this program set, or is setting: a list for each of dial, mode, decoder
        self.left = None                    # the last STATE since the last tune
        self.up = (self.found or {}).get('up')      # the radio's uptime as last read, and when that was
        self.ended_by, self.dark, self.own_at = None, None, 0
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
        except (OSError, ValueError):
            pass
        try:
            if file:
                with open(os.path.join(self.a.out, file), 'a') as f:
                    f.write(line + '\n')
        except OSError:
            pass

    def once(self, text):
        if text not in self.said:
            self.said.add(text)
            self.say(text)

    def status(self, text, over=False):
        """status.json, for --status; a full disk leaves the old one"""
        self.status_text, path = text, os.path.join(self.a.out, 'status.json')
        try:
            with open(path + '.new', 'w') as f:
                json.dump({'utc': int(self.now()), 'over': over, 'text': text}, f)
            os.replace(path + '.new', path)
        except OSError:
            pass

    def save(self):
        try:
            self.counts.save()
        except OSError as e:
            self.say('the counts are not saved: %s' % e.strerror)

    def on_air(self, how):
        if not self.unkeying:
            raise Stop('keyed', 'the radio was transmitting or about to (%s)' % how, KEYED)

    def own(self):
        """a change the radio shows now may still come from what this program just asked for"""
        return self.clock() < self.own_at + self.OWN

    def turned(self, st, was):
        return '%s was changed at the radio' % ('the dial' if st['rx_hz'] != was[0] else 'the mode')

    @staticmethod
    def moved(st, was):
        """which of the VFO's other settings isn't as it was, '' for none"""
        for bit, name in ((2, 'split'), (4, 'the VFO'), (16, 'the TX range')):
            if (st['flags'] ^ was['flags']) & bit:
                return name
        for k, name in (('filter_hz', 'the filter width'), ('power_step', 'the power step'), ('power_dw', 'the power'), ('rit_hz', 'RIT'), ('xit_hz', 'XIT')):
            if k in was and st.get(k) != was[k]:
                return name
        return ''

    def diag(self, f):
        """DIAG section 0: since when the radio is up, how the start before ended, and whether its screen is dark"""
        w = struct.unpack('<%dI' % (len(f['data']) // 4), f['data'])
        if f['section'] or len(w) < 3:
            return
        self.up = {'ms': w[1], 'at': time.clock_gettime(time.CLOCK_BOOTTIME), 'utc': self.now(), 'pc': boot_id()}
        self.ended_by, was = w[-1], self.dark
        self.dark = bool(w[DARK] >> 8 & 1) if len(w) > DARK + 1 and w[10] == DIAG_MAGIC else None
        if self.armed and was and self.dark is False and not self.own():
            raise Stop('human', "the radio's dark screen lit: a key, the knob or a message there", PERSON)

    # every message from the radio
    def sink(self, m, f):
        if m == T.SETTING and f['item'] == TX_LOCK and f['flags'] & 1:
            self.lock_now = bool(f['value'])
        if m == T.STATE:
            self.state = f
            if f['flags'] & F_TX:
                self.on_air('STATE')
            if self.armed:
                if not f['flags'] & F_LOCK:
                    raise Stop('human', 'TX lock was turned off at the radio', PERSON)
                if self.tuned and (f['rx_hz'], f['mode']) != self.tuned:
                    raise Stop('human', self.turned(f, self.tuned), PERSON)
                what = self.moved(f, self.left) if self.tuned and self.left and not self.own() else ''
                if what:
                    raise Stop('human', '%s was changed at the radio' % what, PERSON)
                if self.tuned:
                    self.left = f
        elif m == T.DIAG:
            self.diag(f)
        elif m == T.METERS:
            self.meters = f
            if self.armed:
                self.volts.append((self.clock(), f['battery_mv'] / 1000))
                self.temps.append((self.clock(), f['pa_temp_x10'] / 10))
        elif m == T.ACCESS:
            had, self.access = self.access and self.access['access'] == 2, f
            if had and f['access'] != 2 and (self.armed or f['reason'] == 6):
                if f['reason'] == 4:
                    raise LinkLost('the radio dropped the link')
                self.taken = True
                if not self.unkeying:       # the unkey goes on without control
                    raise Stop('human', 'control was taken back at the radio (reason %d)' % f['reason'], PERSON)
        elif m == T.FT8_STATE:
            self.decoder_now = f['mode']
            if self.armed and self.tuned and f['mode'] != JS8_FIRST + self.cur[1]:
                raise Stop('human', 'the decoder was changed at the radio', PERSON)
        elif m == T.JS8_TX:
            self.js8_tx = f
            if f['run']:
                self.on_air('JS8')
            if self.armed and f['flags'] >> 1:
                raise Stop('doubt', "JS8's automatic replies were turned on", PERSON)
        elif m == WSPR_STATE:
            self.wspr = f
            if f['run'] > 1:
                self.on_air('the WSPR beacon')
            if self.armed and f['on']:
                raise Stop('doubt', 'the WSPR beacon was turned on', PERSON)
        elif m == T.PTT_STATE and not f['on'] and f['reason'] == 1 and f['txcheck'] in TRIPS:
            self.on_air('a key-up ended by a protection, code %d' % f['txcheck'])
        elif m == TX_STATE or m == T.PTT_STATE and f['on'] or m == T.FT8_TX and f['run']:
            self.on_air('TX_STATE' if m == TX_STATE else T(m).name)
        elif not self.armed:
            return
        elif m == T.PTT_STATE and f['reason'] == 1:
            self.blocked += 1               # something asked for TX and the radio refused it
        elif m == T.SETTING:
            if f['item'] == TX_LOCK or f['item'] in OFF_ROWS:
                if f['flags'] & 1 and f['item'] == TX_LOCK and not f['value']:
                    raise Stop('human', 'TX lock was turned off at the radio', PERSON)
                if f['flags'] & 1 and f['item'] in OFF_ROWS and f['value']:
                    raise Stop('doubt', '%s was turned on at the radio' % OFF_ROWS[f['item']], PERSON)
            elif f['flags'] & 2 and f['item'] not in (DECODING, *CLOCK_ROWS) and not self.own():      # pushed: changed by a key or a page there
                raise Stop('human', 'a setting was changed at the radio (row 0x%04X, now %s)' % (f['item'], f['text']), PERSON)
        elif m in (T.JS8_LIST, T.JS8_MSG) and self.cur and f['sub'] < len(js8_count.SPEEDS):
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
            raise Stop('clean', 'stopped by a signal' if self.killed else 'the STOP file is there', DONE)
        if self.a.until and self.now() >= self.a.until:
            raise Stop('clean', 'the end time given has come', DONE)

    def wait(self, secs, until=lambda: False):
        end = self.clock() + secs
        while not until() and self.clock() < end:
            self.s.pump(0.1)
        return until()

    # the start of a session
    def connect(self):
        self.armed, self.looked, self.tuned, self.cur = False, self.asked, None, None
        self.state = self.js8_tx = self.wspr = self.access = self.meters = self.decoder_now = self.at = self.dark = None
        self.own_at = self.clock()
        self.s = Session(Port(self.a.port), self.sink, self.clock)
        self.counts.joiner.clear()
        ack = self.s.request(T.HELLO, T.HELLO_ACK, major=1, minor=6, max_payload=1024, name='js8-listen')
        self.release = ack['release']
        st = self.s.request(T.STATE_GET, T.STATE)           # sink() ends the run if it is transmitting
        self.at = st['rx_hz'], st['mode']
        if ack['caps'] & CAPS != CAPS:
            raise Stop('refused', 'this radio has no JS8, meters or settings on its link', PERSON)
        self.can_send = bool(ack['caps'] & oproto.CAP_JS8_TX)
        self.can_wspr = bool(ack.get('caps2', 0) & CAP2_WSPR)
        self.restarted(ack.get('caps2', 0) & oproto.CAP2_DIAG)

    def restarted(self, can_say):
        """Since this program last had the radio: switched off and on by somebody ends the run, a restart by itself doesn't."""
        was, self.up = self.up, None
        if can_say:
            try:
                self.s.request(T.DIAG_GET, T.DIAG, section=0, arg=0)
            except RadioError:
                pass
        if not self.ours or self.asked or not (self.tried or self.ending or self.a.unattended):
            return
        if not was or not self.up:
            raise Stop('person', 'the link was lost, and this radio can not say whether somebody switched it off and on meanwhile', PERSON)
        same_pc = was['pc'] and was['pc'] == self.up['pc']
        gone = self.up['at'] - was['at'] if same_pc else self.up['utc'] - was['utc']
        off = (int(gone * 1000) - (self.up['ms'] - was['ms']) + (1 << 31)) % (1 << 32) - (1 << 31)     # the uptime starts over after 49.7 days
        if abs(off) <= 1000 * (self.UP_SLACK if same_pc else self.PC_SLACK) + abs(gone):               # and 0.1 % for the two clocks
            return
        if self.ended_by not in (FAULTED, WATCHDOG):
            raise Stop('person', 'the radio was switched off and on, or lost its power' if self.ended_by != RESCUED else
                       'the radio restarted through its rescue, after faults in a row', PERSON)
        self.say('the radio restarted by itself (%s): going on' % ('a fault in it' if self.ended_by == FAULTED else 'its watchdog'))
        f, o, self.left = self.found, self.ours, None       # it may have come up on what it had saved: as found, or as set since
        self.ours = {'rx_hz': o['rx_hz'] + [f['rx_hz']] + (self.sch.dials() if self.sch else []), 'mode': o['mode'] + [0, USB, f['mode']],
                     'decoding': o['decoding'] + [0, f['decoding']], 'lock': [0, 1]}

    def take_control(self):
        try:
            self.s.request(T.CONTROL, T.ACCESS, want=1)
        except RadioError as e:
            raise Stop('refused', 'the radio gave no control (%s)' % e, PERSON)
        end = self.clock() + 40             # the radio may ask the person at it
        while self.access['access'] == 1 and self.clock() < end:
            if not self.ending:
                self.asked_to_stop()
            self.s.send(T.PING, token=0)
            self.wait(1, lambda: self.access['access'] != 1)
        if self.access['access'] != 2:
            raise Stop('refused', 'the radio gave no control (access %(access)d, reason %(reason)d): set USB control to Allow' % self.access, PERSON)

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
        if self.can_wspr:
            self.wait(self.SETTLE, lambda: self.wspr)
            if not self.wspr:
                return 'the WSPR beacon can not be read'
            if self.wspr['on']:
                return 'the WSPR beacon is on'
        return ''

    def changed(self):
        """what at the radio isn't as this program left it, '' when all is; reads only"""
        st, was = self.state, self.left
        for k, name in (('rx_hz', 'the dial'), ('mode', 'the mode')):
            if st[k] not in self.ours[k]:
                return name
        if was and self.moved(st, was):
            return self.moved(st, was)
        if self.decoder() not in (None, *self.ours['decoding']):
            return 'the decoder'
        return '' if self.lock_on() in self.ours.get('lock', [1]) else 'TX lock'

    def decoder(self):
        """the Digital decoding row, or FT8_STATE's mode, the same numbers, on a radio that doesn't list the row: it is on
        no page since decoders-mode, so the link answers ERROR 3. The radio sends FT8_STATE after HELLO, after a change
        and to FT8_CLOCK. None: not known"""
        try:
            return self.s.setting(DECODING)
        except RadioError:
            self.wait(self.SETTLE, lambda: self.decoder_now is not None)
            return self.decoder_now

    def lock_on(self):
        """TX lock as the radio has it now, 1 or 0"""
        try:
            self.s.setting(TX_LOCK)
        except RadioError:                  # STATE says it too
            self.lock_now = bool(self.s.request(T.STATE_GET, T.STATE)['flags'] & F_LOCK)
        return int(self.lock_now)

    def look(self):
        """Before anything is touched: is the radio as this program left it, after a lost link or a crash?"""
        what = self.changed() if self.ours else ''
        if what and self.tried:
            raise Stop('person', '%s was changed at the radio while the link was down: somebody has the radio' % what, PERSON)
        if what and self.a.unattended:
            raise Stop('person', '%s was changed at the radio since the run before was cut off: somebody has the radio' % what, PERSON)
        if what:                            # TX lock still on is the earlier run's, not the owner's: that goes back as found then
            on = self.lock_on()
            self.carry = {k: self.found[k] for k in ('tx_lock', 'lock_why') if k in self.found} if on else {}
            self.say('%s was changed since the run that ended early: this run puts back what it finds now%s' % (
                what, ', and TX lock as that run found it' if on else ''))
            self.found, self.ours = None, {}
        self.looked = True

    def quiet(self):
        """Nothing on the radio may key by itself; read before anything is changed."""
        why = self.may_key()
        if why:
            raise Stop('refused', '%s: turn it off first' % why, PERSON)

    def write_found(self):
        self.found.update(last=self.ours, up=self.up)
        try:
            with open(self.found_path + '.new', 'w') as f:
                json.dump(self.found, f)
                f.flush()
                os.fsync(f.fileno())
            os.replace(self.found_path + '.new', self.found_path)
        except OSError:
            self.unsaved = True
            try:
                os.remove(self.found_path + '.new')
            except OSError:
                pass
            raise
        self.unsaved = False

    def note_found(self):
        """what was found is on the disk since the start, so a full disk now ends no run"""
        try:
            self.write_found()
        except OSError as e:
            self.once('found.json can not be written (%s): still listening, but a run killed now would take the listening dial for yours' % e.strerror)

    def aim(self, dials=(), decoders=(), modes=(USB,), lock=()):
        """what is about to be set counts as this program's from here on, also if the link drops half-way"""
        o = self.ours
        self.ours = {'rx_hz': o.get('rx_hz', []) + list(dials), 'mode': o.get('mode', []) + list(modes),
                     'decoding': o.get('decoding', []) + list(decoders), 'lock': o.get('lock', [1]) + list(lock)}
        self.note_found()

    def lock(self):
        f = self.s.request(T.JS8_SEND, T.JS8_TX, action=4, value=0, text='') if self.can_send else None
        if f and f['flags'] >> 1:           # an older radio doesn't say what it holds, so off is also sent
            raise Stop('refused', "JS8's automatic replies stay on", PERSON)
        new = self.found is None
        if new:
            st = self.state
            self.found = {'rx_hz': st['rx_hz'], 'mode': st['mode'], 'decoding': self.decoder(), 'tx_lock': self.s.setting(TX_LOCK), **self.carry}
        if not self.ours:
            self.ours = {**{k: [self.found[k]] for k in ('rx_hz', 'mode', 'decoding')}, 'lock': [1]}
        self.ours['lock'] = sorted({1, self.lock_on()})     # cut off before it is on, that is no change by somebody
        try:
            self.write_found()
        except OSError as e:
            self.found = None if new else self.found
            raise Stop('refused', 'found.json can not be written: %s' % e.strerror, PERSON)
        on, self.touched, self.own_at = False, True, self.clock()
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
            if on:
                raise Stop('human', why, PERSON)    # it went on, so it goes back; nothing else was changed
            if new:
                self.forget()               # nothing was changed
            raise Stop('refused', why, PERSON)
        self.armed, self.own_at, self.ours['lock'] = True, self.clock(), [1]
        self.note_found()

    def forget(self):
        os.remove(self.found_path)
        self.found = None
        self.ours = {}

    def set_dial(self, hz, mode):
        self.tuned = None
        st = self.s.request(T.STATE_GET, T.STATE)
        if self.at and (st['rx_hz'], st['mode']) != self.at:
            raise Stop('human', self.turned(st, self.at), PERSON)
        self.own_at = self.clock()
        self.s.request(T.STATE_SET, T.STATE, mask=0x05, rx_hz=hz, mode=mode)
        self.at = None                      # not known until it is read back
        want = (hz, 2 if mode == 3 else mode)               # CW reverse reads back as CW
        end = self.clock() + self.SETTLE
        while (self.state['rx_hz'], self.state['mode']) != want:
            if self.clock() > end:
                return False
            self.s.request(T.STATE_GET, T.STATE)
        self.at = want
        return True

    def own_side(self):
        """After a decoder was started or stopped: the radio puts the sideband on the new mode's own by itself (voice is LSB
        under 10 MHz), so LSB for USB or back on the same dial is no person. The mode as it is now"""
        self.own_at = self.clock()
        st = self.s.request(T.STATE_GET, T.STATE)
        if self.at and (st['rx_hz'], st['mode']) != self.at:
            if st['rx_hz'] != self.at[0] or {st['mode'], self.at[1]} != {0, USB}:
                raise Stop('human', self.turned(st, self.at), PERSON)
            self.at = st['rx_hz'], st['mode']
        return st['mode']

    def set_decoder(self, mode):
        """the decoder as it was found; False when the link can't set it"""
        if not mode:
            return mode == 0
        try:
            return self.s.setting(DECODING, mode) == mode
        except RadioError as e:
            if e.code != BAD_VALUE:
                raise
        if JS8_FIRST <= mode < JS8_FIRST + 4:
            return self.s.request(T.JS8_CTL, T.JS8_CTL, mode=mode - JS8_FIRST + 1, offset_ms=0)['mode'] == mode - JS8_FIRST + 1
        return mode in FT8_MODES and self.s.request(T.FT8_CTL, T.FT8_STATE, ok=lambda f: f['mode'] == mode, mode=mode)['mode'] == mode

    def tune(self, want):
        hz, sub = want
        self.left = None
        self.aim([hz], [JS8_FIRST + sub], (USB, 0))
        if not self.set_dial(hz, USB):
            raise Stop('clean', 'the radio does not tune to %.4f MHz USB' % (hz / 1e6), PERSON)
        if self.s.request(T.JS8_CTL, T.JS8_CTL, mode=sub + 1, offset_ms=0)['mode'] != sub + 1:
            raise Stop('clean', 'JS8 did not start', PERSON)
        if self.own_side() == 0:            # somebody's pick for JS8 is LSB, where nothing decodes: USB for the run
            self.found['js8_lsb'] = True
            if not self.set_dial(hz, USB):
                raise Stop('clean', 'the radio does not tune to %.4f MHz USB' % (hz / 1e6), PERSON)
        self.decoder_now = JS8_FIRST + sub
        self.ours = {'rx_hz': [hz], 'mode': [USB], 'decoding': [JS8_FIRST + sub], 'lock': [1]}
        self.note_found()
        self.tuned, self.cur, self.due = (hz, USB), want, None
        self.bands = sorted({*self.bands, band(hz)})
        self.counts.joiner.clear()
        text = 'listening on %.4f MHz, JS8 %s' % (hz / 1e6, oproto.JS8_SUBS[sub])
        self.say(text)
        self.status(text + '. TX lock is on, set by this program, and goes back as it was found at the end. To do: nothing.')

    def try_tune(self, want):
        """a dial the radio refuses once (it is busy) is tried again each minute"""
        try:
            self.tune(want)
            self.refusals = 0
        except RadioError as e:
            self.lost_control(e)
            self.refusals += 1
            if self.refusals == 5:
                raise Stop('clean', 'the radio refused the next turn five times (%s)' % e, PERSON)
            self.tuned = self.cur = None
            self.counts.joiner.clear()
            self.retune_at = self.clock() + self.CHECK
            self.say('the radio refused the next turn (%s): not listening, trying again in a minute' % e)

    def lost_control(self, e):
        if e.code == NO_CONTROL:
            self.taken = True
            raise Stop('human', 'this link has no control any more', PERSON)

    def setup(self):
        self.connect()
        if not self.up:
            self.once("this radio's firmware can not say whether it was switched off and on: a lost link ends the run")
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
                self.asked_to_stop()
                if not self.set_dial(hz, USB):
                    raise Stop('clean', 'the schedule\'s %.4f MHz USB: the radio does not tune there' % (hz / 1e6), PERSON)
            self.tried = True
        self.set_clock()

    def set_clock(self):
        """its answer, FT8_STATE, also says which decoder runs"""
        try:
            self.s.request(T.FT8_CLOCK, T.FT8_STATE, utc_ms=int(self.now() * 1000) % js8_count.DAY_MS)
        except RadioError as e:
            self.lost_control(e)
            self.once('the radio\'s clock is not set (%s)' % e)

    # the hours
    def limits(self):
        """a supply too low or a PA too hot for a whole minute: one bad reading ends nothing"""
        t = self.clock()
        for got, bad, name in ((self.volts, lambda v: 0 < v < self.a.min_volts, 'the supply is under %.1f V' % self.a.min_volts),
                               (self.temps, lambda v: v >= self.a.max_temp, 'the PA is at %.0f C or more' % self.a.max_temp)):
            last = [v for at, v in got if at > t - self.LOW_FOR]
            if got and got[0][0] <= t - self.LOW_FOR and last and all(map(bad, last)):
                raise Stop('clean', name, SUPPLY)

    def check(self):
        """each minute: a change at the radio that no push told of"""
        for item in (TX_LOCK, *OFF_ROWS):
            try:
                self.s.setting(item)        # sink() stops the run on a value it shouldn't have
            except RadioError as e:         # STATE still tells TX lock, and nothing keys with it on
                self.once('%s can not be read (%s); TX lock is on, still listening' % (OFF_ROWS.get(item, 'TX lock'), e))
        self.set_clock()
        if self.cur and self.decoder() not in (None, JS8_FIRST + self.cur[1]):
            raise Stop('human', 'the decoder was changed at the radio', PERSON)
        self.status(self.status_text)

    def hourly(self):
        self.check()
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
            elif t >= self.retune_at and (not self.cur or not self.hold(want)):
                self.try_tune(want)
            if t >= poll:
                self.s.send(T.STATE_GET)    # keeps the session, and reads TX and TX lock
                if self.up:
                    self.s.send(T.DIAG_GET, section=0, arg=0)       # its uptime, and whether its screen is dark
                poll = t + self.POLL
            if t - self.s.heard > self.SILENT:
                raise LinkLost('nothing from the radio for %d s' % self.SILENT)
            self.s.pump()
            self.limits()
            t = self.clock()
            if t - last < 5 and self.cur:   # longer: this computer stalled, and the radio closed the session
                self.counts.note(*self.key(), 'seconds', round(t - last, 3))
            self.hour_s, last = self.hour_s + t - last, t
            if t >= check:
                self.check()
                check = t + self.CHECK
            if self.hour_s >= self.HOUR:
                self.hourly()
            if t >= save:
                self.save()
                self.note_found()           # with the radio's uptime
                save = t + self.SAVE

    # the end
    def close(self):
        if self.s:
            self.s.port.close()
            self.s = None

    def unkey(self):
        """told to stop until it does, ten seconds at most"""
        end = self.clock() + self.UNKEY_FOR
        self.unkeying = True                # what is heard until it stops is this same key-up
        try:
            while True:
                self.s.send(T.PTT, on=0)    # neither needs control
                self.s.send(T.JS8_SEND, action=0, value=0, text='')
                self.on_the_air = bool(self.s.request(T.STATE_GET, T.STATE)['flags'] & F_TX or self.js8_tx and self.js8_tx['run'])
                if not self.on_the_air or self.clock() > end:
                    return not self.on_the_air
                self.wait(0.3)
        finally:
            self.unkeying = False

    def never_unlock(self, why):
        """TX lock stays on for good: this run, a later one and --restore all go by found.json"""
        if self.found and not self.found['tx_lock']:
            self.found.update(tx_lock=1, lock_why=why)
            try:
                self.write_found()
            except OSError:
                pass                        # this run still holds it, and last_line() then doesn't name --restore

    def put_back(self, stop):
        """'' when the radio is as found, else what isn't"""
        how, self.armed, self.tuned = stop.how, False, None
        if how == 'keyed' and self.s:       # the unkey goes out before anything else
            try:
                if not self.unkey():
                    if self.found:
                        raise Stop('keyed', '', KEYED)
                    return 'it does not stop transmitting'
            finally:
                self.never_unlock(stop.why.split('; then ')[-1])
        if how in ('keyed', 'doubt'):
            self.never_unlock(stop.why.split('; then ')[-1])
        f = self.found
        if f is None:
            return ''
        if how in ('refused', 'person'):
            return 'what an earlier run set is still on the radio, and this run changed nothing' if not self.tried else 'nothing was put back'
        self.s.request(T.STATE_GET, T.STATE)        # sink() raises on TX
        if not (self.access and self.access['access'] == 2):
            if self.taken:
                return 'without control nothing can be put back'
            self.take_control()
        what = '' if self.looked or how == 'human' or not self.ours else self.changed()
        self.looked = True
        if f.get('lock_why') and not self.asked and self.s.setting(TX_LOCK, 1) != 1:
            return 'TX LOCK DOES NOT STAY ON'
        if what:
            return '%s was changed at the radio, so nothing is put back' % what
        if how != 'human':
            self.left = None                # from here on this program's own changes: a dropped link here is no person
            self.aim([f['rx_hz']], [0, f['decoding']], [0, USB, f['mode'], 2 if f['mode'] == 3 else f['mode']])
            if f.get('js8_lsb') and self.at and self.at[1] == USB and self.decoder() in range(JS8_FIRST, JS8_FIRST + 4):
                self.set_dial(self.at[0], 0)        # JS8's own pick again, while JS8 is on
            self.s.request(T.JS8_CTL, T.JS8_CTL, mode=0, offset_ms=0)
            self.own_side()
            if not self.set_dial(f['rx_hz'], f['mode']):
                return 'the dial or mode did not go back'
            self.notes = [] if self.set_decoder(f['decoding']) else ['Which decoder was on before is not known: none is on now.' if f['decoding'] is None else
                                                                     'The decoder that was on before can not be set from here: pick it at the radio.']
            side = self.at[1]
            if self.own_side() != side and not self.set_dial(f['rx_hz'], f['mode']):
                return 'the sideband did not go back'
        why = '' if f['tx_lock'] else self.may_key()
        if why:
            self.never_unlock(why)
        if f['tx_lock']:
            self.lock_why = f.get('lock_why', '')
            self.forget()
            return ''
        self.aim(modes=(), lock=[0])
        self.s.unlock = True
        if self.s.setting(TX_LOCK, 0) != 0:
            return 'TX lock did not go off'
        self.forget()
        return ''

    def finish(self, stop):
        """puts back what it can within a minute, and returns the exit code and the last line"""
        end, again, self.ending, answers = self.clock() + self.FINISH_FOR, bool(self.found), True, False
        self.touched = self.touched or again
        while True:
            try:
                if again and not self.s:
                    self.connect()
                left = self.put_back(stop)
                break
            except Stop as e:
                why = '; then '.join(x for x in (stop.why, e.why) if x)
                if e.how == 'keyed':        # it keyed, or still does, while it was being put back: told to stop again
                    stop = Stop('keyed', why if stop.how != 'keyed' else stop.why, KEYED)
                    left = 'it was transmitting while it was put back'
                elif e.how == 'human' and stop.how != 'human':      # somebody turned the dial: only TX lock goes back
                    stop = Stop('human', why, PERSON if stop.code in (DONE, FAULT) else stop.code)      # no restart after that
                    left = 'somebody is using the radio'
                elif e.how == 'person':     # switched off and on: nothing is touched any more
                    if stop.how in ('keyed', 'doubt'):
                        self.never_unlock(stop.why.split('; then ')[-1])
                    stop = Stop(stop.how, stop.why, PERSON if stop.code in (DONE, FAULT) else stop.code)
                    left = e.why + ', so nothing is put back'
                    break
                else:
                    left = e.why
                    break
            except (LinkLost, RadioError) as e:             # a key-up can knock USB out: back for the unkey
                left, again = str(e), True
                if isinstance(e, LinkLost):
                    self.close()
                if self.clock() < end:
                    self.once('not all put back yet (%s): trying for up to a minute' % e)
                    time.sleep(min(1, self.RETRY))
            except Exception as e:
                left = 'a fault in this program: %s' % type(e).__name__
                break
            if self.clock() > end:
                break
        try:
            if self.s:
                self.lock_on()
                answers = True
                self.s.send(T.CONTROL, want=0)
                self.s.send(T.BYE)
        except Stop as e:                   # TX begun after TX lock went back is not this program's to end
            answers = True
            if e.how == 'keyed':
                self.notes = self.notes + ['It began to transmit just as this program let go of it: look at the radio.']
        except (LinkLost, RadioError):
            pass
        self.close()
        if not left and stop.code == 0 and os.path.exists(self.stop_path):
            try:
                os.remove(self.stop_path)   # it has done its work: the next run starts without it
            except OSError as e:
                self.notes = self.notes + ['The STOP file can not be removed (%s): the next run ends at once.' % e.strerror]
        return stop.code or (LINK if left or self.lock_why else DONE), 'ended: %s. %s' % (stop.why, self.last_line(stop, left, answers))

    def last_line(self, stop, left, answers):
        """what the radio's state is and what to do, in plain words"""
        f, on, s = self.found, self.lock_now, []
        if self.on_the_air:
            s += ['THE RADIO IS STILL TRANSMITTING and this link can not stop it: let go of PTT, or switch the radio off.']
        if left:
            s += ['NOT AS FOUND: %s.' % left if f or self.on_the_air else 'Not all is put back: %s.' % left]
        elif stop.how == 'keyed' and not self.touched:
            s += ['It was told to stop transmitting, and did; nothing else was changed.']
        elif not self.touched:
            s += ['Nothing was changed.']
        elif stop.how == 'human':
            s += ['The dial and mode are as they were left at the radio.']
        else:
            s += ['The radio is as found.' if not self.lock_why else 'The dial and mode are as found.']
        s += self.notes
        if self.bands:
            s += ['The last dial of %s is now the schedule\'s.' % ' and '.join(self.bands)]
        if not answers:
            s += ['The radio does not answer. ' + ('TX lock was %s when last read.' % ('on' if on else 'off') if on is not None else 'TX lock was not read.')]
        elif self.lock_why:
            s += ['TX lock is left on (%s).' % self.lock_why]
        else:
            s += ['TX lock is %s.' % ('on' if on else 'off')]
        if f and not answers:
            do = 'see that the radio is on and plugged in, then run --restore'
        elif f and (left.endswith('nothing is put back') or stop.how == 'person'):
            do = '%s--restore would also put back the dial found at the start, %.4f MHz' % ('to transmit, turn TX lock off at the radio; ' if on else '', f['rx_hz'] / 1e6)
        elif f:
            do = 'run --restore'
        elif self.lock_why:
            do = 'look at the radio for what could transmit, then turn TX lock off there'
        elif not answers and on is None:
            do = 'see that the radio is on and plugged in, look at TX lock there, then start again'
        elif on:
            do = 'nothing; to transmit, turn TX lock off at the radio'
        elif stop.how == 'keyed':
            do = 'look at the radio for what transmitted'
        else:
            do = 'nothing'
        if f and self.unsaved:              # what is on the disk isn't the last word: --restore could turn TX lock off
            do = 'set the dial back to %.4f MHz at the radio, look at it, then turn TX lock off there; the disk is full, so don\'t run --restore' % (f['rx_hz'] / 1e6)
        return ' '.join(s + ['To do: %s.' % do])

    def run(self):
        self.day = time.strftime('%Y-%m-%d', time.gmtime(self.now()))
        first, lost_at, retry = True, None, 0
        self.ours = (self.found or {}).get('last') or {}
        while True:
            try:
                if first and (self.a.restore or os.path.exists(self.stop_path)):
                    self.asked = True       # asked for: whatever the dial is now
                    try:
                        self.connect()
                    except LinkLost:        # with nothing to put back it was only to read TX lock
                        if self.found:
                            raise
                        self.close()
                    raise Stop('clean', ('only putting the radio back%s' if self.found else 'no earlier run left anything to put back%s') % ('' if self.a.restore else ', the STOP file was there: start again'), DONE)
                self.asked_to_stop()
                self.setup()
                if lost_at is not None:
                    self.say('the link is back')
                first, lost_at = False, None
                self.listen()
            except RadioError as e:         # an answer: the link is there
                stop = Stop('clean' if self.armed else 'refused', 'the radio refused what this program needs (%s)' % e, PERSON)
                break
            except LinkLost as e:
                self.close()
                self.armed = False
                if first and not (self.found and self.a.unattended and not self.a.restore):
                    stop = Stop('clean', 'the radio does not answer on %s: %s' % (self.a.port, e), LINK)
                    break
                if lost_at is None:
                    lost_at, self.drops, retry = self.clock(), self.drops + 1, min(1, self.RETRY)
                    self.say('the link dropped (%s); TX lock stays on in the radio, trying again' % e)
                    self.status('the link is down since %s UTC, trying again. TX lock was %s when last read. To do: see that the radio is on and plugged in.' % (
                        time.strftime('%H:%M', time.gmtime(self.now())), 'on' if self.lock_now else 'off' if self.lock_now is False else 'not known'))
                    self.save()
                if self.clock() - lost_at > self.a.lost_hours * 3600:
                    stop = Stop('clean', 'the link was down for %g hours' % self.a.lost_hours, LINK)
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
                    type(e).__name__, os.path.basename(tb.tb_frame.f_code.co_filename), tb.tb_lineno), FAULT)
                break
        try:
            code, text = self.finish(stop)  # the radio first, then the files
        except Exception as e:
            code, text = stop.code or LINK, 'ended: %s. A fault in this program while it put the radio back (%s): TX lock may be on. To do: run --restore.' % (
                stop.why, type(e).__name__)
        self.status(text, over=True)
        for name, write in (('the last hour', self.hour_s and self.hour_line), ('the last day', self.hour_s and (lambda: self.day_line(self.day))),
                            ('the counts', not self.a.restore and self.save), ('the messages', self.keep and self.keep.close)):
            try:                            # what can't be written changes nothing in how the run ended
                if write:
                    write()
            except Exception as e:
                self.say('%s: not all written (%s)' % (name, type(e).__name__))
        self.say(text, 'hourly.txt')        # the last line there is
        return code


def open_counts(path, load):
    """the counts, and what to say when the file was damaged: it is put aside then, not lost"""
    try:
        return js8_count.Counts(path, *load), ''
    except (ValueError, KeyError, TypeError, AttributeError) as e:
        aside = next(p for n in range(1, 10000) for p in ['%s.unreadable-%d' % (path, n)] if not os.path.exists(p))
        os.replace(path, aside)
        return js8_count.Counts(path, *load), 'counts.json could not be read (%s): the counts start anew, the old file is %s' % (type(e).__name__, os.path.basename(aside))


def hold_lock(out, wait=1.0):
    """the one run's lock on `out`, None when another run has it"""
    one, end = open(os.path.join(out, 'lock'), 'a'), time.monotonic() + wait
    while True:
        try:
            fcntl.flock(one, fcntl.LOCK_EX | fcntl.LOCK_NB)
            return one
        except BlockingIOError:
            if time.monotonic() > end:
                return None
            time.sleep(0.1)


def show_status(out):
    """from the files alone: never opens the radio's port"""
    try:
        with open(os.path.join(out, 'status.json')) as f:
            st = json.load(f)
    except (OSError, ValueError):
        st = None
    one = hold_lock(out, 0) if os.path.isdir(out) else open(os.devnull)
    if one:
        one.close()
    ago = (time.time() - st['utc']) / 60 if st else 0
    if not one:
        if not st or st['over']:
            print('running, but it has not said yet what it does: see its log')
        else:
            print('running: %s%s' % (st['text'], '' if ago < 3 else ' BUT it last said so %d minutes ago: see its log.' % ago))
    elif st and st['over']:
        print('not running since %s UTC, %s' % (time.strftime('%Y-%m-%d %H:%M', time.gmtime(st['utc'])), st['text']))
    elif os.path.exists(os.path.join(out, 'found.json')):
        print('not running: it was cut off%s and put nothing back. It had turned TX lock on, so TX lock is on unless somebody turned it off at the radio. '
              'To do: run --restore.' % (', last heard of at %s UTC' % time.strftime('%Y-%m-%d %H:%M', time.gmtime(st['utc'])) if st else ''))
    else:
        print('not running, and no run left anything to put back. TX lock is not known from here: see the radio. To do: nothing.')
    n = {}
    for path in glob.glob(os.path.join(glob.escape(out), 'counts*.json')):      # one for each release of the radio
        try:
            with open(path, encoding='utf-8') as f:
                for d in json.load(f)['days'].values():
                    for k in ('seconds', 'messages', 'words'):
                        n[k] = n.get(k, 0) + d.get(k, 0)
        except (OSError, ValueError, KeyError, AttributeError):
            print('%s can not be read' % os.path.basename(path))
    print('so far: %.1f hours listened, %d messages, %d words (saved every 5 minutes)' % (n.get('seconds', 0) / 3600, n.get('messages', 0), n.get('words', 0)))
    return 0


def in_repository(path):
    path = os.path.realpath(path)
    while path != os.path.dirname(path):
        if os.path.exists(os.path.join(path, '.git')):
            return True
        path = os.path.dirname(path)
    return False


def utc(text):
    """--until's time, as seconds since 1970"""
    return datetime.datetime.strptime(text, '%Y-%m-%dT%H:%M').replace(tzinfo=datetime.timezone.utc).timestamp()


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter, epilog='exit codes:\n' + '\n'.join(
        '  %d  %s%s' % (code, what, '; the service starts again' if again else '') for code, (again, what) in EXITS.items()))
    p.add_argument('--port')
    p.add_argument('--schedule')
    p.add_argument('--out', default=OUT)
    p.add_argument('--turn', type=int, default=60, help='minutes for each submode of a line with more than one (60)')
    p.add_argument('--until', type=utc, metavar='YYYY-MM-DDTHH:MM', help='end by itself at this time, UTC, and put the radio back (no end)')
    p.add_argument('--lost-hours', type=float, default=24, help='give up when the link stays down this long (24)')
    p.add_argument('--min-volts', type=float, default=11.5, help='stop when the supply is under this for a minute (11.5)')
    p.add_argument('--max-temp', type=float, default=50, help='stop when the PA is this hot for a minute (50 C)')
    p.add_argument('--keep-messages', action='store_true', help='keep every message whole, on this computer (off)')
    p.add_argument('--keep-free', type=float, default=5, help='keep none while fewer GB than this are free (5)')
    p.add_argument('--restore', action='store_true', help='only put the radio back as the last run found it')
    p.add_argument('--status', action='store_true', help='only say what the radio\'s state is and what to do; opens no port')
    p.add_argument('--unattended', action='store_true', help='started again by itself after a crash: leaves a radio somebody used since alone, and waits for one that does not answer')
    a = p.parse_args(argv)
    if a.status:
        return show_status(a.out)
    if not a.port:
        p.error('--port is needed')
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
    one = hold_lock(a.out)                  # held until this program ends
    if not one:
        raise SystemExit('another listen.py is running with ' + a.out)
    counts, note = open_counts(os.path.join(a.out, 'no-counts' if a.restore else 'counts.json'), js8_count.load())     # --restore needs none
    r = Runner(a, sch, counts)
    if note:
        r.say(note)
    for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(sig, lambda *_: setattr(r, 'killed', True))
    return r.run()


def start(argv=None):
    """main(), and its exit code whatever the disk does: Python itself ends with 120 when its last output can't be written"""
    try:
        code = main(argv)
    except SystemExit as e:                 # a text says why it doesn't start: as any refusal
        code = e.code or DONE
        if isinstance(code, str):
            try:
                print(code, file=sys.stderr)
            except OSError:
                pass
            code = PERSON
    for f in (sys.stdout, sys.stderr):
        try:
            f.flush()
        except (OSError, ValueError):
            os.dup2(os.open(os.devnull, os.O_WRONLY), f.fileno())
    return code


if __name__ == '__main__':
    sys.exit(start())
