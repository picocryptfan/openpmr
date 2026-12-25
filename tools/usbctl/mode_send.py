#!/usr/bin/env python3
"""mode_send: sends one mode over the USB link, watches it, keeps the record and puts the radio back.

Three TX reviews' findings are mended, the third's not yet looked at again: docs/reports/mode-send.md says who may key with it.

    python3 -I tools/usbctl/mode_send.py MODE --hz HZ --step N [--station FILE]                      a dry run: opens no port
    python3 -I tools/usbctl/mode_send.py MODE --hz HZ --step N --station FILE --run DIR --key --bench   one send, a load on the port
    ... --key --air                                                                                  one send, an antenna on it

MODE: cw, rtty, psk31, ft8, ft4, js8, olivia, hell, sstv, packet. docs/reports/mode-send.md has the bench steps.

On an antenna a short test send comes first. On 40 and 20 m, when it doesn't read an SWR under 2, the radio's own Hold TUNE carrier
(outside_tune.py) gives an outside tuner 3 s, 3 times at most in a run and in an hour on a band, a test send after each.

What keys the radio is a frame from Sender.key_frames(), let out once each by send_guard() after Sender.may_key() and
Sender.last_look() passed.
usbctl.py's own allowlist is not touched: it refuses these frames as before, and every other frame here goes through it.
Exit 0 sent and put back, 1 sent with something off or NO SEND (the tuner didn't match; the last line says which), 2 stopped (the
last line says why), 3 refused before any key-up.
KEY_DIR/mode-send.stop is written before the first key-up and goes only at a clean end: a stop, a kill or a full disk
leaves it, and no keyed run starts until a person has looked and deleted it.
A send runs under mode_guard.py, a process of its own that unkeys the radio when this one dies, hangs or runs over.

--station FILE holds CALL=... and GRID=... lines. They are never printed or written to a record.
"""
from __future__ import annotations

import argparse
import contextlib
import csv
import fcntl
import functools
import glob
import importlib.util
import itertools
import json
import os
import re
import signal
import stat
import struct
import subprocess
import sys
import tempfile
import termios
import time
import types

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("mode_send_usbctl", os.path.join(HERE, "usbctl.py"))
uc = importlib.util.module_from_spec(_spec)
sys.modules["mode_send_usbctl"] = uc
_spec.loader.exec_module(uc)
rx, T = uc.rx, uc.T
_spec = importlib.util.spec_from_file_location("mode_send_tune", os.path.join(HERE, "outside_tune.py"))
O = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(O)

FT8_STATION, FT8_SEND, FT8_TX, PACKET = 0x95, 0x96, 0x97, 0x98
JS8_SEND, JS8_TX = 0x9E, 0x9F
SSTV_SEND, SSTV_PUT, SSTV_TX = 0xB1, 0xB2, 0xB3
POWER_BY = uc.ITEM + 1015        # "Power set by", 0 watts, 1 steps: the screens and the knob, no drive (pmr171_eepromcal_glue.h). In every
                                 # image with it a step sent is the step keyed, and "Low power" is gone
MODE_ITEM = 0x1031               # the "Mode" settings row (docs/protocol.md, SET_VALUE)
MODE_NONE = 20                   # it reads this in a mode not on its list: could not be put back
CLOCK_ITEMS = (0x101B, 0x101C, 0x101D)   # "Time: hour", "Time: minute", "Time: second": the radio pushes them as its clock runs
STATION_ITEM = uc.ITEM + 525     # "FT8 station", a text row: its SETTING holds the call sign and grid
OLIVIA_ITEM = uc.ITEM + 667      # "Olivia pair"
OLIVIA_PAIRS = ((4, 125), (4, 250), (8, 250), (8, 500), (16, 500), (16, 1000), (32, 1000), (64, 2000))   # tones, Hz; then
                                 # the same for Contestia (pmr171_olivia_glue.c)
CAPS = {"text": 1 << 12, "ft8": 1 << 14, "packet": 1 << 15, "js8": 1 << 18, "sstv": 1 << 26}
CAPS2 = {"hell": 1 << 7}         # HELLO_ACK's second word: a mode not here needs none of it

PA_MAX_C, SUPPLY_MIN_MV, SWR_MAX = 50.0, 11500, 3.0
OWN_FLAGS = 0x49                 # STATE flags this run's own steps change: 1 transmitting, 8 TX lock on, 0x40 the watts are a guess there. The
                                 # rest (2 split, 4 VFO B, 16 region lock) are a hand's; TX lock itself is read by its own row
SWR_MIN_MW = 80                  # under this forward power the radio's SWR is a filler, 1.0 or the last one (meters.h
                                 # METERS_SWR_FWD_MIN_W): not a reading
AIR_SWR_S = 1.0                  # --air: an SWR is read this soon after the key-up, or it stops
AIR_TOP_W, AIR_LOW_W = 5.0, 4.0  # --air: the highest step, and the most of the first send, by the owner's meter (steplimit.py)
AIR_READ_MW = 140                # --air: the uncorrected forward power the first send needs. Under it the detector's rest level alone reads
                                 # as SWR 1.7 to 2.6 into a perfect match (docs/reports/reflected-offset.md)
SWR_GO = 2.0                     # --air: the send goes out only on a first send that read under this
SWR_AIR, AIR_N = 2.0, 3          # --air, in the send: over this on so many readings in a row ends it, at any power
TEST_FROM_S, AIR_FROM_S = 0.5, 1.0        # the rise doesn't count: the first send is judged from here, the send's readings in a row from here
SWR_SHOWN_DW, SWR_SEEN_S = 7, 5.0         # a live SWR counts at this many tenths of a watt shown; none for so long stops a send
AIR_MOST_W = O.MOST_W            # --air: a reading of the radio's meter over this stops the send, whatever the step's limit is
AIR_FIRST = range(8, 15)         # --air: the first send's steps
AIR_FIRST_S, AIR_FIRST_MAX_S = 2.5, 3.0   # --air: the first send is cut after this long, and stopped for good past that
READINGS = os.path.join("rota", "tx-results.tsv")   # in KEY_DIR: the rota's key-ups on the owner's antenna
TUNE_BANDS = ("40m", "20m")      # --air: where the radio's carrier for an outside tuner may go out (the owner, 25 Dec 2026)
TUNE_STEP = 12                   # the step set for it: the radio's own for about 5 W in CW there (firmware/tuner/tuner.c). It keys the lower of
                                 # the two, so nothing keys over this
WATTS = uc.ITEM + uc.POWER_WATTS # "Power in watts", 0.1 W, 0 while the power is a step: O.SET_DW for the 7 W carrier alone
TRIES_FILE = "tune-tries.tsv"    # in KEY_DIR, beside the stop file: every carrier's band and time (outside_tune.py)
PUSH_S = 3.0                     # the radio looks at every settings row once in about 2.5 s and pushes the changed ones: what follows
                                 # this run's own changes comes this late, and is not a hand
GAP_S = 30.0                     # between sends, from usbctl's own record of the last key-up
HELL_DARK_S = 5.0                # Hell with no forward power read this long stops: the radio's own no-power trip doesn't watch it
HOT_S, COLD_S = 0.5, 2.0         # nothing read for this long, able to key and not
POLL_S = 0.03
UNKEY_S = 75.0                   # the unkey is tried this long: past the radio's own 60 s TX timer
TIMER_S = 60                     # the radio's TX timer, the backstop; every longest send below is under it
PTT_EVERY_S = 0.2                # the radio unkeys 1 s after the last (OPROTO_PTT_TIMEOUT_MS)
STEP_MAX = 25
TEXT_MAX = 60
HELL_MAX = 140                   # Hell's whole text, the call sign in it: 58.8 s, inside the TX timer
HELL_HZ = {1: 1000, 0: -2000}    # where Hell's tone is from the dial, by STATE's mode, 1 USB and 0 LSB (docs/reports/hell-send.md)
HELL_WIDE = 250                  # Hz each side of the tone
BUSY = ((7047500, 7050500), (7074000, 7081000), (14074000, 14083000))      # where FT8, FT4 and JS8 are: no Hell on an antenna there
SSTV_ROBOT36, SSTV_W, SSTV_ROWS, SSTV_PART = 2, 320, 240, 160
AUDIO_HZ = 1500                  # FT8, FT4 and JS8: the lowest tone

# Bands a send may go out on. 160 m, 60 m (channels), 12 m and everything over 30 MHz are left out.
BANDS = {"80m": (3500000, 4000000), "40m": (7000000, 7300000), "30m": (10100000, 10150000), "20m": (14000000, 14350000),
         "17m": (18068000, 18168000), "15m": (21000000, 21450000), "10m": (28000000, 29700000)}
BENCH_BANDS = {"10m"}            # the station antenna doesn't match it (docs/reports/tx-modes.md): --bench only
_HF = ("80m", "40m", "30m", "20m", "17m", "15m", "10m")
# Each mode's peak drive at a step against CW's (firmware/wattset/drivewin.h, docs/reports/window-guard.md). steplimit.py's tables were
# read in FM. PSK31's isn't written down: its tone is made as RTTY's is, and this is test_digsend's bound on it.
FM_L, CW_L, PATH_L, RTTY_L, PSK_L = 0.875, 1.0, 1.037, 1.109, 1.2


class Mode:
    def __init__(self, row, kind, longest, margin, wide, bands=_HF, ups=1, wait=4.0, quiet=0.4, call=False, slot=0.0, target=0, cap="text", level=PATH_L):
        self.row = row           # the Mode row's number
        self.kind = kind         # text, ft8, js8, sstv, packet
        self.longest, self.margin = longest, margin   # s of one key-up (cw: of the whole send), and the margin on it
        self.wide = wide         # Hz each side of the dial that must be in the band
        self.bands, self.ups, self.wait, self.quiet = bands, ups, wait, quiet
        self.call, self.slot, self.target, self.cap = call, slot, target, cap
        self.level = level       # its peak drive at a step against CW's

    @property
    def max_s(self):
        return self.longest + self.margin


# longest: FT8 79 x 160 ms, FT4 105 x 48 ms, JS8 79 x 320 ms (Slow; the radio's own speed is kept), Robot 36 the VIS's
# 910 ms and 240 rows of 150 ms (firmware/sstv/sstv.h), a packet of 60 characters at 1200 baud with its preamble. The text
# modes: chosen here, and a text that would run longer is refused. wide: the sound's 3 kHz on either side, as RTTY and
# PSK31 go out on the side set; narrow FM's 8 kHz.
MODES = {
    "cw": Mode(2, "text", 30.0, 2.0, 1000, ups=12, quiet=1.5, target=1, level=CW_L),
    "rtty": Mode(5, "text", 30.0, 2.0, 3000, target=2, level=RTTY_L),
    "psk31": Mode(6, "text", 30.0, 2.0, 3000, target=3, level=PSK_L),
    "olivia": Mode(13, "text", 45.0, 2.0, 3000, target=4),
    "hell": Mode(16, "text", 58.8, 1.0, 3000, target=5),
    "ft8": Mode(7, "ft8", 12.64, 1.5, 3000, wait=18.0, call=True, slot=15.0, cap="ft8"),
    "ft4": Mode(12, "ft8", 5.04, 1.5, 3000, wait=12.0, call=True, slot=7.5, cap="ft8"),
    "js8": Mode(8, "js8", 25.28, 1.5, 3000, ups=3, wait=35.0, call=True, slot=15.0, cap="js8"),
    "sstv": Mode(18, "sstv", 36.91, 2.5, 3000, cap="sstv"),
    "packet": Mode(17, "packet", 3.0, 1.5, 8000, bands=("10m",), call=True, cap="packet", level=FM_L),
}
# The radio's own carrier for an outside tuner, from FM: the radio puts CW on for it and gives FM back.
CARRIER = Mode(4, "carrier", O.CARRIER_S, O.OVER_S, 1000, wait=O.START_S, level=CW_L)
# Which program reads which mode, from a --record file; "" where the program has no command for a file. None was run here.
READERS = {
    "cw": ("fldigi, CW", "File, Audio, Playback"), "rtty": ("fldigi, RTTY-45", "File, Audio, Playback"),
    "psk31": ("fldigi, BPSK31", "File, Audio, Playback"), "olivia": ("fldigi, Olivia at the radio's pair", "File, Audio, Playback"),
    "hell": ("fldigi, Feld Hell", "File, Audio, Playback"),
    "ft8": ("WSJT-X's jt9", "jt9 -8 FILE.wav"), "ft4": ("WSJT-X's jt9", "jt9 -5 FILE.wav"),
    "js8": ("JS8Call", "live only: JS8Call listening to the same sound device"),
    "sstv": ("QSSTV", "Receive, from a sound file"), "packet": ("Dire Wolf's atest", "atest FILE.wav"),
}
MORSE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- .-- -..- -.-- --.. "
    "----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----. -..-.").split()))
# The only frames whose bytes go to the record: none of these can hold a call sign.
LOG_HEX = {T.STATE, T.STATE_GET, T.STATE_SET, T.METERS, T.PTT, T.PTT_STATE, T.SET_GET, T.SET_VALUE, T.SETTING, T.ERROR,
           T.ACCESS, T.CONTROL, T.SUBSCRIBE, uc.TX_STATE, uc.DIAG_GET, uc.DIAG, SSTV_SEND, SSTV_TX}
STOP_FILE = "mode-send.stop"
# Every signal that would end or suspend this program and can be caught, but a crash's own.
CATCH = sorted(signal.valid_signals() - {signal.SIGKILL, signal.SIGSTOP, signal.SIGCHLD, signal.SIGCONT, signal.SIGURG, signal.SIGWINCH,
                                         signal.SIGPIPE, signal.SIGXFSZ, signal.SIGSEGV, signal.SIGBUS, signal.SIGFPE, signal.SIGILL,
                                         signal.SIGABRT, signal.SIGTRAP, signal.SIGSYS})
BEAT_DIR = os.environ.get("XDG_RUNTIME_DIR") or "/dev/shm"      # in memory: a full disk doesn't stop the beat
GUARD_START_S, GUARD_LOST_S = 8.0, 2.0

Refused = uc.Refused

SIGNALS = types.SimpleNamespace(got=[], may_raise=True, held=0)


def on_signal(num, _frame):
    """Every signal is kept in got, and look() and between() end the run on it whatever became of the exception. One raises
    in a run, and none inside an unbroken() function: a later one can't cut the unkey short."""
    SIGNALS.got.append(num)
    if SIGNALS.may_raise and not SIGNALS.held:
        SIGNALS.may_raise = False
        raise KeyboardInterrupt(f"signal {num}")


def hold_signals():
    """From here to the end no signal raises."""
    SIGNALS.may_raise = False


def new_signals():
    SIGNALS.got, SIGNALS.may_raise, SIGNALS.held = [], True, 0


def unbroken(f):
    """No signal raises in f, which goes on whatever it catches: its caller asks signalled() after it."""
    @functools.wraps(f)
    def g(*a, **k):
        SIGNALS.held += 1
        try:
            return f(*a, **k)
        finally:
            SIGNALS.held -= 1
    return g


def signalled():
    """Raises Stop when a signal has come at any time in this run."""
    if SIGNALS.got:
        raise Stop(f"the run was ended (signal {SIGNALS.got[0]})")


class NoSend(Exception):
    """No send this time: the outside tuner didn't match. Nothing is wrong at the radio, and all is put back."""


class Stop(Exception):
    """Unkey, stop for good. touched: somebody is at the radio or the USB went: nothing is put back but the TX lock."""

    def __init__(self, why, touched=False, control=True):
        super().__init__(why)
        self.touched, self.control = touched, control


# --- the watchdog's side of this script (mode_guard.py) ---------------------------------------------------------
class Unmatched(Stop):
    """On a band with the tuner's carrier: the test send read an SWR over the limit, or the radio's SWR trip ended it or the carrier.
    The key-up ends at once, and the tuner gets its next try."""


def boot():
    return time.clock_gettime(time.CLOCK_BOOTTIME)


def start_ticks(pid):
    """When a process started, as /proc has it: with the pid, which process it is."""
    with open(f"/proc/{pid}/stat") as f:
        return f.read().rsplit(")", 1)[1].split()[19]


def put_beat(fd, phase):
    os.pwrite(fd, f"{phase:<8}{boot():016.3f}\n".encode(), 0)


def get_beat(fd):
    """(phase, when), or None when it can't be read."""
    b = os.pread(fd, 64, 0)
    try:
        return (b[:8].decode().strip(), float(b[8:24])) if len(b) == 25 else None
    except ValueError:
        return None


def write_whole(path, text):
    """The file with this text, or as it was and an OSError."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = f"{path}.{os.getpid()}.tmp"
    try:
        with open(tmp, "w") as f:
            f.write(text)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    except BaseException:
        with contextlib.suppress(OSError):
            os.remove(tmp)
        raise


def guard_run(unit):
    """What starts the guard outside this process's own group, session and memory limit."""
    keep = ("OPENPMR_RADIO_LOCK", "XDG_STATE_HOME", "OPENPMR_REAL", "OPENPMR_TEST", "PYTEST_CURRENT_TEST", "PYTEST_VERSION")
    return ["systemd-run", "--user", "--quiet", "--collect", f"--unit={unit}", "-p", "TimeoutStopSec=5",
            *(f"--setenv={n}={os.environ[n]}" for n in keep if n in os.environ), "--"]


class Guard:
    """mode_guard.py started and seen running, or Refused. beat(phase): rest (TX lock on), send, out (the unkey), done, over."""

    def __init__(self, port, stop, note, longest):
        self.phase, self.dir = "rest", tempfile.mkdtemp(prefix="openpmr-mode-", dir=BEAT_DIR)
        self.fd, self.life = os.open(os.path.join(self.dir, "beat"), os.O_RDWR | os.O_CREAT | os.O_EXCL, 0o600), None
        self.beat("rest")
        pid = os.getpid()
        argv = [sys.executable, "-I", os.path.join(HERE, "mode_guard.py"), self.dir, str(pid), start_ticks(pid), port,
                os.path.abspath(stop), os.path.abspath(note), f"{longest:.1f}"]
        try:
            subprocess.run(guard_run(f"openpmr-mode-guard-{pid}") + argv, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=GUARD_START_S, check=True)
            end = time.monotonic() + GUARD_START_S
            while self.lost():
                if time.monotonic() > end:
                    raise Refused(f"the watchdog was not seen running in {GUARD_START_S:.0f} s")
                time.sleep(0.05)
        except (OSError, subprocess.SubprocessError) as e:
            self.beat("done")
            raise Refused(f"the watchdog did not start ({type(e).__name__})") from None
        except BaseException:
            self.beat("done")
            raise

    def beat(self, phase=None):
        self.phase = phase or self.phase
        put_beat(self.fd, self.phase)

    def lost(self):
        """No sign of life from the guard for GUARD_LOST_S."""
        if self.life is None:
            with contextlib.suppress(OSError):
                self.life = os.open(os.path.join(self.dir, "life"), os.O_RDONLY)
        got = get_beat(self.life) if self.life is not None else None
        return got is None or boot() - got[1] > GUARD_LOST_S


def hold_dtr(port):
    """HUPCL on, so that the port's close, a kill's too, lowers DTR and the radio ends the send; DTR up. Both read back.
    What HUPCL was; None on a port with no descriptor (a test's)."""
    fd = getattr(port, "fd", None)
    if fd is None:
        return None
    if hasattr(port, "excl"):
        port.excl()                                      # another program's open fails from here (TIOCEXCL)
    was = termios.tcgetattr(fd)[2] & termios.HUPCL
    uc.hupcl(port)
    if not termios.tcgetattr(fd)[2] & termios.HUPCL:
        raise Refused("HUPCL does not go on: a kill would not end the send")
    with contextlib.suppress(OSError):                   # a pty has no DTR
        fcntl.ioctl(fd, termios.TIOCMBIS, struct.pack("I", termios.TIOCM_DTR))
        if not struct.unpack("I", fcntl.ioctl(fd, termios.TIOCMGET, bytes(4)))[0] & termios.TIOCM_DTR:
            raise Refused("DTR does not go up")
    return was


def others_on(port):
    """The pids of other programs with this port open, as far as this user may see: each keeps DTR up after a kill."""
    fd = getattr(port, "fd", None)
    if fd is None:
        return []
    want, me, got = os.fstat(fd).st_rdev, str(os.getpid()), set()
    for f in glob.glob("/proc/[0-9]*/fd/*"):
        pid = f.split("/")[2]
        with contextlib.suppress(OSError):
            st = os.stat(f)
            if pid != me and stat.S_ISCHR(st.st_mode) and st.st_rdev == want:
                got.add(int(pid))
    return sorted(got)


class HeldLog:
    """The frames log, kept in memory from before a key-up to after its unkey: a stalled disk would stop the script there,
    and a process waiting for a disk can't be killed, nor its port closed."""

    def __init__(self, f):
        self.f, self.kept = f, None

    def write(self, text):
        if self.kept is None:
            self.f.write(text)
        else:
            self.kept.append(text)

    def hold(self):
        """On the disk what there is, then nothing more until let_go()."""
        if self.kept is None:
            self.kept = []
            self.f.flush()

    def let_go(self):
        kept, self.kept = self.kept or [], None
        for text in kept:
            self.f.write(text)

    def close(self):
        try:
            self.let_go()
        finally:
            self.f.close()


class NoLog:
    def write(self, _text):
        pass


def longest_s(m):
    """From the arming to the end of one send: what the guard allows it."""
    return m.wait + (m.max_s if m.ups == 1 or a_whole(m) else m.max_s * m.ups + 35.0 * (m.ups - 1)) + 5.0


def readings(band):
    """{step: the least forward watts read there} from the rota's key-ups on the band; {} with no such file."""
    got = {}
    with contextlib.suppress(OSError, UnicodeDecodeError):
        with open(os.path.join(uc.KEY_DIR, READINGS)) as f:
            for row in csv.DictReader(f, delimiter="\t"):
                with contextlib.suppress(KeyError, TypeError, ValueError):
                    hz, step, w = int(row["khz"]), int(row["step"]), float(row["watts"])
                    if band_of(hz if hz > 10 ** 6 else hz * 1000) == band and int(row["ms"]) > 0:      # both units are in it
                        got[step] = min(got.get(step, w), w)
    return got


def fm_step(step, level):
    """The step, with a decimal, at which FM has the drive a mode of this level has at step: drive goes with the step
    (firmware/wattstab/wattstab.h)."""
    return round(step * level / FM_L, 6)


def own_w(row, at):
    """The owner's meter at an FM step with a decimal: a straight line between two steps read, the last one's past the end. The curve
    bends up there, so the line is on the safe side of it."""
    known = [(s, w) for s, w in enumerate(row, 1) if w is not None]
    s0, w0 = next((x for x in reversed(known) if x[0] <= at), known[0])
    s1, w1 = next((x for x in known if x[0] >= at), known[-1])
    return w0 if s1 <= s0 else w0 + (w1 - w0) * (at - s0) / (s1 - s0)


def air_steps(band, level=FM_L):
    """(the first send's step, the highest) for --air, for a mode's own level. The highest: up to it the owner's meter would read no more
    than AIR_TOP_W on the band; a band not measured takes the lowest of the measured ones. The first: the highest of AIR_FIRST at
    AIR_LOW_W or less there that gives AIR_READ_MW, by the rota's key-ups at the FM step under it, or at one they don't have by
    steplimit.py's; None when none does, or the band was never measured."""
    t, name = uc.step_limit(), band.replace("m", " m")
    own = t.OWNER_W
    rows = [own[name]] if name in own else [own[b.replace("m", " m")] for b in BANDS if b.replace("m", " m") in own]
    top = min(sum(1 for _ in itertools.takewhile(lambda s: own_w(r, fm_step(s, level)) <= AIR_TOP_W, range(1, STEP_MAX + 1))) for r in rows)
    if name not in own:
        return None, top
    seen = readings(band)

    def raw(s):
        n = min(int(fm_step(s, level)), STEP_MAX)
        return seen.get(n, t.RAW_W[name][n - 1] or 0.0)
    return next((s for s in reversed(AIR_FIRST) if s <= top and own_w(own[name], fm_step(s, level)) <= AIR_LOW_W
                 and raw(s) * 1000 >= AIR_READ_MW), None), top


def power_rows(k):
    """What a step sent drives at, by the image's own rows: ({item: value} that must still read so before the key-up, whether
    it has the "Low power" row, to be set to 1). Reads only; Refused where the step sent may not be the step keyed.
    test.15: "Low power" off holds a step under the tuner's floor up to it, on keys it as set. From watts-screen on that row is
    gone and "Power set by" is there: a step sent by the link ends the watts and that floor (RadioManagement_SetPowerStep,
    pwr_form), whichever way "Power set by" stands. On both STATE gives the step in use, the floor in it: may_key() and
    every look compare it."""
    def row(item):
        try:
            return k.item(item)[0]
        except rx.RadioRefused as e:
            if e.code != 3:                              # 3: no such row
                raise
            return None
    watts, low, by = (row(i) for i in (uc.ITEM + uc.POWER_WATTS, uc.ITEM + uc.LOW_POWER, POWER_BY))
    if watts:
        raise Refused(f"Power in watts is on ({watts / 10:g} W): set a power step first, at the radio or over the link")
    if low is None and (watts is None or by not in (0, 1)):
        raise Refused("this image has no Low power row, and not the Power in watts and Power set by rows that came in its place: "
                      "what a low step drives at is not known")
    return {i: v for i, v in ((uc.ITEM + uc.POWER_WATTS, watts), (POWER_BY, by)) if v is not None}, low is not None


def olivia_secs(pair, text):
    """How long the text takes at the radio's pair: a block of silence, the text's, one more (ol_tx.c); None: no such pair."""
    if not 0 <= pair < 2 * len(OLIVIA_PAIRS):
        return None
    tones, bw = OLIVIA_PAIRS[pair % len(OLIVIA_PAIRS)]
    chars = tones.bit_length() - 1
    return ((2 + -(-len(text) // chars)) * (64 if pair < len(OLIVIA_PAIRS) else 32) + 1) * tones / bw


def band_of(hz, wide=0):
    return next((n for n, (lo, hi) in BANDS.items() if lo <= hz - wide and hz + wide <= hi), None)


def read_station(path):
    """(call, grid) from the file named; an error never repeats what the file holds."""
    got = {}
    try:
        with open(path) as f:
            for line in f:
                m = re.match(r"\s*(?:export\s+)?(\w+)\s*=\s*[\"']?([A-Za-z0-9/]*)[\"']?\s*$", line)
                if m:
                    got[m.group(1).upper()] = m.group(2).upper()
    except (OSError, UnicodeDecodeError):
        raise Refused("the station file can't be read") from None
    call = next((got[k] for k in ("CALL", "CALLSIGN", "CALL_SIGN", "MYCALL") if k in got), "")
    grid = next((got[k] for k in ("GRID", "LOCATOR", "MYGRID") if k in got), "")[:4]
    if not re.fullmatch(r"(?=.*[0-9])[A-Z0-9/]{3,11}", call) or not re.fullmatch(r"[A-R]{2}[0-9]{2}", grid):
        raise Refused("the station file has no CALL= and GRID= lines the radio could send")
    return call, grid


def ax25(call, info):
    """A UI frame to the address TEST with no digipeater, without its FCS (PACKET)."""
    if not re.fullmatch(r"[A-Z0-9]{3,6}", call):
        raise Refused("packet needs a call sign of 3 to 6 letters and digits, with no /")
    def addr(c, last):
        return bytes(ord(x) << 1 for x in c.ljust(6)) + bytes([0x60 | last])
    return addr("TEST", 0x80) + addr(call, 1) + b"\x03\xf0" + info


def cw_secs(text, wpm):
    units = 0
    for w in text.split():
        units += 7 - 3 + sum(3 + sum(1 + (3 if c == "-" else 1) for c in MORSE[ch]) - 1 for ch in w)
    return units * 1.2 / wpm


def text_secs(mode, text, wpm=None):
    """How long the text keys at most; None where the radio's own setting decides (Olivia's pair)."""
    return {"cw": lambda: cw_secs(text, wpm), "rtty": lambda: 1.0 + len(text) * 0.33,   # each with a shift
            "hell": lambda: round((len(text) + 7) * 0.4, 3),                                     # 7 columns of 14 at 245 a second; the dots and the space
            "psk31": lambda: 2.0 + len(text) * 0.384}.get(mode, lambda: None)()         # 12 bits each at most


def sstv_part(row, x0):
    """160 pixels of the test picture: eight colour bars, a grey ramp in the lowest fifth."""
    bars = (0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000)
    px = []
    for x in range(x0, x0 + SSTV_PART):
        g = x * 255 // (SSTV_W - 1)
        px.append(bars[x * 8 // SSTV_W] if row < SSTV_ROWS * 4 // 5 else (g >> 3) << 11 | (g >> 2) << 5 | g >> 3)
    return struct.pack("<BBHH", 0, SSTV_ROBOT36, row, x0) + struct.pack(f"<{SSTV_PART}H", *px)


STOPS = [(T.PTT, b"\x00"), *((uc.TEXT_SEND, bytes([t, uc.TS_CLEAR])) for t in (1, 2, 3, 4, 5)),
         (FT8_SEND, struct.pack("<BBH", 0, 0, 0)), (JS8_SEND, struct.pack("<BH", 0, 0)), (SSTV_SEND, b"\x00\x00")]


def send_guard(data, granted):
    """The one gate every frame goes through. granted: the exact frames Sender.last_look() let out, (type, payload), each once
    (PTT on: until ungranted). Anything else must be one that can't key: a stop, or a set-up frame below; the rest is
    usbctl's own allowlist with its --tx off, so nothing it would key with passes either."""
    if len(data) < 8 or data[:2] != rx.SYNC or len(data) != (data[2] | data[3] << 8) + 8:
        raise Refused("not a link frame")
    mtype, p = data[4], bytes(data[6:-2])
    if (mtype, p) in granted:
        if mtype != T.PTT:
            granted.remove((mtype, p))
        return mtype
    if (mtype, p) in STOPS:
        return mtype
    if mtype == T.SET_VALUE and len(p) == 6 and struct.unpack("<Hi", p)[0] == MODE_ITEM and 0 <= struct.unpack("<Hi", p)[1] < MODE_NONE:
        return mtype
    if mtype == FT8_STATION or mtype == T.FT8_CLOCK and len(p) == 4 or mtype == SSTV_PUT and len(p) == 6 + 2 * SSTV_PART:
        return mtype
    if mtype == uc.TEXT_STATE_GET and p == b"\x01":
        return mtype
    return uc.link_guard(data, tx=False)


O.add(sys.modules[__name__])     # the watchdog imports this file, so it sends the carrier's stop too


class Link(uc.Link):
    """usbctl's link with send_guard in place of its allowlist, and a record that holds no call sign."""

    def __init__(self, port, log, clock):
        super().__init__(port, log, False, clock)
        self.granted, self.life, self.log_bad, self.on_setting = set(), None, "", None

    def _note(self, way, mtype, seq, p):
        """Never raises: a full disk or a lost log must not keep a frame from the radio, or an answer from this script."""
        try:
            q = p[:15] if mtype == T.SETTING else p      # a text row's text, the station's among them, stays out
            self.log.write(json.dumps({"t": round(self.clock() - self.t0, 3), "dir": way, "type": mtype, "seq": seq, "len": len(p),
                                       **({"hex": q.hex()} if mtype in LOG_HEX else {})}) + "\n")
        except Exception as e:                           # noqa: BLE001
            self.log_bad = type(e).__name__

    def pump(self, timeout):
        n = len(self.inbox)
        super().pump(timeout)
        if self.life is not None:
            self.life()
        if self.on_setting is not None:                  # here, as a request drops the ones that came before it
            for m, _, p in self.inbox[n:]:
                if m == T.SETTING and len(p) >= 7:
                    self.on_setting(*struct.unpack_from("<H", p), *struct.unpack_from("<i", p, 3))

    def send(self, mtype, payload=b""):
        self.seq = (self.seq + 1) & 0xFF
        data = uc.frame(mtype, self.seq, payload)
        send_guard(data, self.granted)
        self.port.write(data)                            # the radio first, the log after
        self._note("out", mtype, self.seq, payload)
        self.last_out = self.clock()
        return self.seq

    def item(self, item, value=None):
        """A settings row by its own item id: (value, min, max, flags)."""
        p = self.request(T.SET_GET if value is None else T.SET_VALUE,
                         struct.pack("<H", item) if value is None else struct.pack("<Hi", item, value), {T.SETTING})
        got, flags, v, lo, hi = struct.unpack_from("<HBiii", p)
        if got != item or not flags & 1:
            raise Refused(f"settings row 0x{item:04X} gave no number")
        return v, lo, hi, flags


class Sender:
    """One send: set-up, limits, key-up, watch, unkey, put back."""

    def __init__(self, a, station, log, opener=None, clock=time.monotonic, sleep=time.sleep, wall=time.time, boot=None, popen=subprocess.Popen, out=None, guard=None):
        self.new_guard, self.guard, self.watching = guard or (Guard if opener is None else None), None, False
        self.stop_file = self.note_file = self.stem = ""
        self.step, self.sent, self.hup_was, self.log_bad = a.step, False, None, ""
        self.link_gone = False                   # lost while the settings went back
        self.short, self.wary, self.keep = False, False, {}      # the first send on an antenna; a changed setting stops; {item: value}
        self.a, self.m, self.station, self.log, self.live = a, MODES[a.mode], station, log, opener is None
        self.opener, self.clock, self.sleep, self.wall = opener or uc.RadioPort, clock, sleep, wall
        self.boot = boot or (lambda: time.clock_gettime(time.CLOCK_BOOTTIME))
        self.popen, self.out, self.k, self.port = popen, out or sys.stdout, None, None
        self.fig = {"mode": a.mode, "hz": a.hz, "step": a.step, "watts": 0.0, "swr": None, "pa_c": None, "supply_v": None,
                    "keyups": 0, "keyed_s": 0.0, "ended": ""}
        self.found, self.own, self.base, self.n0 = {}, {}, None, None
        self.hot = self.keyed_any = False
        self.caught = []                         # what an unkey or a TX lock went on past
        self.on_t = self.first_t = self.off_t = self.tstate = self.meters = self.asked = None
        self.w = self.st = None
        self.push = {}                           # the last FT8_TX, JS8_TX, SSTV_TX and first empty TEXT_STATE since the send
        self.rows_t, self.ptt_t, self.rec, self.first, self.st_was = {}, None, None, None, None
        self.fresh, self.high, self.swr_t = [], 0, None          # TX_STATEs not judged yet; how many over in a row; the last SWR that counted
        self.tuning = None                       # O.Watch, while the tuner's carrier is watched
        self.tunable = self.tripped = False      # the image has the carrier and its rows; the SWR trip ended the last key-up
        self.seven, self.watts = False, 0        # its carrier is the 7 W one; the watts set for the next key-up, 0.1 W, 0: a step
        self.left_dw = 0                         # the watts sent, until STATE or the row was read without them
        self.dropped, self.none, self.fwd_t = "", False, None    # the radio's word that the SWR ended it; no send; when power was last read
        self.ctx = types.SimpleNamespace(       # what usbctl's gap record reads
            a=argparse.Namespace(gap_file=os.path.join(uc.KEY_DIR, uc.KEY_RECORD), tot=longest_s(self.m) + TIMER_S, gap=GAP_S, dry=False,
                                 row="mode-send"),      # tot: a run cut off keyed up to its send's end, and the TX timer after
            wall=wall, boot=self.boot, clock=clock, sleep=sleep, live=self.live, tx_timer=TIMER_S, x_keyups=0, t_look=None,
            rec=lambda *a, **k: None, out=self.out)

    def say(self, text):
        print(text, file=self.out, flush=True)

    @property
    def matching(self):
        """The test send or the carrier on a band with the tuner's carrier: there a high SWR is a try that failed, not a stop for good."""
        return self.a.air and band_of(self.a.hz) in TUNE_BANDS and (self.short or self.m is CARRIER)

    # --- the session and one read ---------------------------------------------------------------------------
    def open(self, control=True):
        raw = self.opener(self.a.port)
        self.port = uc.QuickPort(raw)
        try:
            was = hold_dtr(raw)
            self.hup_was = was if self.hup_was is None else self.hup_was
        except Exception:                                # noqa: BLE001
            if control:                                  # before a send it must hold; an unkey goes on without
                raise
        self.k = Link(self.port, self.log, self.clock)
        self.k.life, self.k.on_setting = self.alive, self.setting
        self.tstate = self.meters = self.asked = None
        ack = rx.hello(self.k, control=control)
        self.k.request(T.SUBSCRIBE, struct.pack("<BBH", uc.Stream.METERS, 10, 0), {T.SUBSCRIBED})
        return ack

    def alive(self, looked=False):
        """The sign of life for the guard: while a send is watched, only a pass over the limits (looked) gives one."""
        if self.guard is not None and (looked or not self.watching):
            self.guard.beat()

    def setting(self, item, value):
        """Every SETTING the radio sends, asked for or not. From the end of the set-up to the unkey one with a value this run
        neither set nor found is somebody's hand; the clock's rows change by themselves."""
        if self.wary and item not in CLOCK_ITEMS and self.own.get(item, self.keep.get(item)) != value:
            raise Stop("a setting was changed at the radio", touched=True)

    @unbroken
    def close(self, clean=False):
        """clean: the radio is unkeyed and locked, so HUPCL goes back as it was; else it stays on and the close lowers DTR."""
        if self.k is not None:
            self.log_bad = self.log_bad or self.k.log_bad
            with contextlib.suppress(BaseException):
                self.k.send(T.BYE)
        if self.port is not None:
            if clean and self.hup_was == 0 and self.port.fd is not None:
                with contextlib.suppress(Exception):
                    t = termios.tcgetattr(self.port.fd)
                    t[2] &= ~termios.HUPCL
                    termios.tcsetattr(self.port.fd, termios.TCSANOW, t)
            with contextlib.suppress(BaseException):
                self.port.close()
        self.k = self.port = None

    def read(self):
        """The key-up record and STATE asked for and read, the pushes taken; Stop when either doesn't come in time."""
        try:
            if self.asked is not None:
                while self.clock() - self.asked < POLL_S:
                    self.k.pump(max(0.001, POLL_S - (self.clock() - self.asked)))
            t0 = self.asked = self.clock()
            ids, got = (self.k.send(uc.DIAG_GET, b"\x01\x00"), self.k.send(T.STATE_GET)), {}
            end = t0 + (HOT_S if self.hot else COLD_S)
            while True:
                box, self.k.inbox = self.k.inbox, []
                for q in box:
                    self.take(q, ids, got)
                if len(got) == 2:
                    break
                if self.clock() >= end:
                    raise Stop(f"a missed read: nothing for {self.clock() - t0:.2f} s", touched=True)
                self.k.pump(min(0.02, max(0.001, end - self.clock())))
        except (rx.LinkLost, OSError) as e:
            raise Stop(f"the USB link was lost ({type(e).__name__})", touched=True) from e
        except uc.Stop as e:
            raise Stop(str(e)) from e
        except (struct.error, IndexError, rx.RadioRefused) as e:
            raise Stop(f"a failed read: {type(e).__name__}") from e
        self.w, self.st = got["w"], got["st"]
        if self.tuning is not None:
            self.tuning.state(self.st)

    def take(self, q, ids, got):
        m, seq, p = q
        if self.tuning is not None and self.tuning.take(m, seq, p):
            return
        if m == uc.DIAG and seq == ids[0]:
            got["w"] = uc.txl_words(p)
        elif m == T.STATE and seq == ids[1]:
            got["st"] = uc.parse_state(p) | {"power_dw": struct.unpack_from("<H", p, 12)[0]}      # the watts set, 0 while it is a step
        elif m == uc.TX_STATE and len(p) >= 24:
            self.tstate = (self.clock(), struct.unpack_from("<HHHhH", p, 8))
            if self.hot and self.a.air:
                self.fresh.append((self.tstate[0], self.tstate[1][0], self.tstate[1][2]))
        elif m == T.METERS and len(p) >= 10:
            self.meters = (self.clock(), struct.unpack_from("<hHHHh", p))
        elif m == T.ACCESS and p[:1] != b"\x02" and self.base is not None:
            raise Stop("control was taken back at the radio", touched=True, control=False)
        elif not self.hot:
            return
        elif m == T.ERROR and len(p) >= 4 and p[1] in (uc.TEXT_SEND, FT8_SEND, JS8_SEND, PACKET, SSTV_SEND, T.PTT, SSTV_PUT):
            raise Stop(f"the radio refused the send: ERROR {p[0]}, detail {p[3]}")
        elif m == T.PTT_STATE and self.matching and p[:3] == b"\x00\x01\x21":
            self.dropped = uc.ptt_why(p)                 # 33, the SWR trip: settle() asks the record whether it was
        elif m == T.PTT_STATE and len(p) >= 3 and not p[0]:
            raise Stop(f"the radio ended or refused TX: {uc.ptt_why(p)}", touched=p[1] in (4, 6))
        elif m in (FT8_TX, JS8_TX) and len(p) >= 4:
            stop = p[2] if m == FT8_TX else p[3]
            self.push[m] = (p[0], stop, p[2] if m == JS8_TX else 0)
            if p[0] == 0 and stop in (4, 5, 10):
                raise Stop("a key, a PTT or another's TX at the radio ended the send", touched=True)
            if p[0] == 0 and stop == 3 and self.matching:
                self.dropped = f"the radio ended the send, reason {stop}"        # a trip among them: as above
                return
            if p[0] == 0 and stop != 8:
                raise Stop(f"the radio ended the send, reason {stop}")
            if m == JS8_TX and p[2] > self.m.ups:
                raise Stop(f"the message takes {p[2]} frames, more than {self.m.ups}")
        elif m == SSTV_TX and len(p) >= 8:
            self.push[m] = struct.unpack_from("<BBHHH", p)
        elif m == uc.TEXT_STATE and len(p) >= 6 and p[0] == self.m.target:
            _, _, queued, room = struct.unpack_from("<BBHH", p)
            if not queued:
                self.push.setdefault(m, room)

    # --- the limits -------------------------------------------------------------------------------------------
    def check(self):
        """Every limit on the reads just taken. Not keyed: the same PA and supply limits from METERS."""
        t, w, st, m, f = self.clock(), self.w, self.st, self.m, self.fig
        keyed = bool(w[11] & 1 or st["flags"] & 1)
        ups = w[1] - self.n0
        if ups < 0:
            raise Stop("the radio restarted", touched=True)
        same = {k: st[k] for k in ("rx_hz", "tx_hz", "mode", "power_step", "power_dw", "xit_hz")} | {"flags": st["flags"] & ~OWN_FLAGS}
        if same != self.base:
            raise Stop("changed at the radio: " + ", ".join(k for k in same if same[k] != self.base[k]), touched=True)
        if (keyed or ups) and not self.hot:
            raise Stop("the radio is transmitting and this run did not key it", touched=True)
        if ups > m.ups:
            raise Stop(f"{ups} key-ups, more than this send's {m.ups}", touched=True)
        if keyed and self.on_t is None:
            self.on_t, self.off_t, self.keyed_any = t, None, True
            self.first_t = t if self.first_t is None else self.first_t
        elif not keyed:
            self.off_t = t if self.off_t is None or self.on_t is not None else self.off_t
            self.on_t = None
        pa = mv = None
        real = bool(ups) and self.real()
        if keyed:
            new = self.tstate if self.tstate is not None and self.tstate[0] >= self.on_t - 0.05 else None
            if t - (new[0] if new else self.on_t) > HOT_S:
                raise Stop(f"a missed read: no TX_STATE for over {HOT_S} s while keyed")
            since = self.first_t if a_whole(m) else self.on_t
            f["keyed_s"] = max(f["keyed_s"], round(t - since, 2))
            most = AIR_FIRST_MAX_S if self.short else m.max_s
            if t - since > most or (w[11] & 1 and w[3] > most * 1000):
                raise Stop(f"keyed longer than the first send's {most} s" if self.short else
                           f"keyed longer than this mode's longest send, {m.longest} s and {m.margin} s")
            if new:
                fwd, _, swr, pa10, mv = new[1]
                pa = None if pa10 == -32768 else pa10 / 10
                f["watts"] = max(f["watts"], fwd / 10)
                self.swr(swr / 100, real)
                over = self.over(shown_w=fwd / 10)
                if over:
                    raise Stop(over)
                self.temps(pa, mv)
                self.fwd_t = t if fwd else self.fwd_t
            if self.a.mode == "hell" and m is not CARRIER and t - max(self.on_t, self.fwd_t or 0.0) > HELL_DARK_S:
                raise Stop(f"no forward power was read for {HELL_DARK_S:g} s")
        else:
            seen = self.meters[0] if self.meters is not None else self.t_open
            if t - max(seen, self.off_t) > COLD_S:
                raise Stop(f"a missed read: no METERS for over {COLD_S} s")
            if self.meters is not None and t - seen <= COLD_S:
                _, _, _, mv, pa10 = self.meters[1]
                self.temps(pa10 / 10 if pa10 else None, mv)
        if ups:
            self.radio_record()
        if self.a.air and m is not CARRIER and self.first_t is not None:
            self.judge()
            if self.hot and self.swr_t is None and t - self.first_t > AIR_SWR_S or keyed and self.swr_t is not None and t - max(self.on_t, self.swr_t) > SWR_SEEN_S:
                raise Stop(self.no_swr())
        return keyed

    def judge(self):
        """The SWR on an antenna, each TX_STATE (5 a second) once, as beacon.py does: the record keeps the highest SWR, the rise included,
        which reads 2 and more into a perfect match. Over 3 ends either send at once; the send ends on three in a row over its own limit."""
        fresh, self.fresh = self.fresh, []
        for t, dw, x100 in fresh:
            if dw < SWR_SHOWN_DW or x100 < 100 or not self.real():
                continue
            v, since, self.swr_t = x100 / 100, t - self.first_t, t
            if v > SWR_MAX and (not self.short or since >= TEST_FROM_S):
                self.fig["swr"] = max(self.fig["swr"] or 0.0, v)
                raise (Unmatched if self.matching else Stop)(f"SWR {v:.2f}, over {SWR_MAX}")
            if since < (TEST_FROM_S if self.short else AIR_FROM_S):
                continue
            self.fig["swr"] = max(self.fig["swr"] or 0.0, v)
            self.high = self.high + 1 if v > SWR_AIR and not self.short else 0
            if self.high >= AIR_N:
                raise Stop(f"SWR {v:.2f}, over {SWR_AIR} on {AIR_N} readings in a row")

    def over(self, peak_mw=None, shown_w=None):
        """Why this key-up shows more forward power than it may, or None: steplimit.py's, read in FM, at the step where FM has this mode's
        drive; on an antenna 8 W shown at most; the carrier's own limits for the carrier."""
        t = uc.step_limit()
        if self.m is CARRIER:
            return O.over(t, self.a.hz, peak_mw, shown_w, O.SEVEN_MOST_W if self.watts else O.MOST_W)
        why = t.over(self.a.hz, min(30, -int(-fm_step(self.step, self.m.level) // 1)), peak_mw, self.w[10] >> 16, shown_w)
        if not why and self.a.air and shown_w is not None and not shown_w <= AIR_MOST_W:
            why = f"{shown_w:.2f} W shown, over {AIR_MOST_W:g} W on an antenna"
        return why

    def real(self):
        """Whether the radio's SWR is a reading, by its record's forward power, the meter scale taken out as steplimit.over() does."""
        return self.w[4] * 100 / (self.w[10] >> 16 or 100) >= SWR_MIN_MW

    def radio_record(self):
        """The limits on the radio's own record of this send."""
        w, f, m = self.w, self.fig, self.m
        f["keyups"], reason = w[1] - self.n0, w[11] >> 8 & 0xFF
        if reason == uc.TRIP_SWR and self.matching and not w[11] & uc.TXL_LIMITS & ~uc.TXL_SWR_ACTED:
            self.tripped = True                      # the rest of the record is looked at first
        elif reason:
            raise Stop(f"the radio's TX protection tripped, reason {reason}")
        if w[11] & uc.TXL_SWR_BAD:
            raise Stop(uc.SWR_BAD)
        f["watts"] = max(f["watts"], w[4] / 1000)
        self.swr(w[6] / 100, self.real())
        over = self.over(w[4])
        if over:
            raise Stop(over)
        if abs(w[2] - self.a.hz) > m.wide or band_of(w[2], m.wide) is None:
            raise Stop(f"keyed on {w[2]} Hz, not {self.a.hz} Hz")
        low, peak = w[21] & 0xFFFF, w[12] >> 16
        if low and len(w) > 21:
            self.temps(0.0, low * 10)
        if peak != 0x8000:
            self.temps(peak - 0x10000 if peak & 0x8000 else peak, SUPPLY_MIN_MV, supply=False)
        if self.tripped:
            raise Unmatched("the radio's SWR trip")

    def no_swr(self):
        return f"no SWR was read at step {self.step}: the radio needs {SWR_MIN_MW / 1000} W forward and read {(self.w[4] if self.w else 0) / 1000:.2f} W"

    def swr(self, v, real):
        if v:
            name = "swr_record" if self.a.air and self.m is not CARRIER else "swr"       # on an antenna judge() has the live ones
            was = self.fig.get(name) or 0.0
            if real:
                self.fig[name] = max(was, v)
            if name != "swr":                            # the record's highest went over 3 after the last look: not the rise
                if real and not self.watching and v > max(was, SWR_MAX):
                    self.fig["swr"] = max(self.fig["swr"] or 0.0, v)
                    raise (Unmatched if self.matching else Stop)(f"SWR {v:.2f}, over {SWR_MAX}, after the last look")
                return
            if not v <= SWR_MAX and self.m is not CARRIER:       # in the carrier it is only noted: the radio's trip acts over 10
                raise (Unmatched if self.matching else Stop)(f"SWR {v:.2f}, over {SWR_MAX}")

    def temps(self, pa, mv, supply=True):
        f = self.fig
        if pa is None or not mv:
            raise Stop("the PA temperature or the supply is not known")
        f["pa_c"] = pa if f["pa_c"] is None else max(f["pa_c"], pa)
        if supply:
            f["supply_v"] = mv / 1000 if f["supply_v"] is None else min(f["supply_v"], mv / 1000)
        if not pa < PA_MAX_C:
            raise Stop(f"PA {pa:.1f} C, the limit is {PA_MAX_C:.0f} C")
        if mv < SUPPLY_MIN_MV:
            raise Stop(f"supply {mv / 1000:.2f} V, under {SUPPLY_MIN_MV / 1000} V")

    def look(self, secs=0.0, until=None):
        """Reads and checks for secs, or until until() is true; whether it was."""
        end = self.clock() + secs
        while True:
            signalled()
            self.read()
            self.check()
            self.alive(looked=True)
            if self.hot and self.guard.lost():
                raise Stop("the watchdog is gone")
            if self.on_t is not None and self.m.kind == "sstv":
                self.feed()
            self.ptt()
            if until is not None and until():
                return True
            if self.clock() >= end:
                return False

    # --- the send ---------------------------------------------------------------------------------------------
    def text(self):
        call = " DE {0} {0}".format(self.station[0]) if self.station else ""
        return (self.a.text or "TEST TEST") .upper() + call

    def key_frames(self):
        """The frames that key this mode, and only this one."""
        m, text = self.m, self.text()
        if m is CARRIER:
            return [O.START]
        if m.kind == "text":
            return [(uc.TEXT_SEND, bytes([m.target, uc.TS_NOW | uc.TS_CLEAR]) + text.encode("ascii"))]
        if m.kind == "ft8":                      # action 3: one message, once; a CQ by action 1 would answer callers
            to = "DE" if self.a.air else "CQ"    # nobody is there to answer a call
            return [(FT8_SEND, struct.pack("<BBH", 3, self.parity, AUDIO_HZ) + "{} {} {}".format(to, *self.station).encode())]
        if m.kind == "js8":
            return [(JS8_SEND, struct.pack("<BH", 2 if self.a.air else 3, AUDIO_HZ))]      # 2: a heartbeat, which programs answer
        if m.kind == "packet":
            return [(PACKET, b"\x00\x01" + ax25(self.station[0], (self.a.text or "TEST").encode("ascii")))]
        return [(SSTV_SEND, bytes([1, SSTV_ROBOT36])), (T.PTT, b"\x01")]

    def may_key(self):
        """The limits that hold before a key-up, each on what was just read."""
        a, m = self.a, self.m
        plan(a, self.station)
        if self.watts and m is not CARRIER:
            raise Refused("the power is still the carrier's")
        if self.base is None or self.st["tx_hz"] != a.hz or self.st["rx_hz"] != a.hz or self.st["power_dw"] != self.watts \
                or not self.watts and self.st["power_step"] != self.step \
                or self.st["flags"] & 7 or self.st["xit_hz"]:
            raise Refused("the radio does not read back the frequency, the step, receive, or split and XIT off")
        if self.k.item(MODE_ITEM)[0] != m.row:
            raise Refused(f"the Mode row does not read {a.mode}")
        self.side()
        if self.short and self.step != self.low:
            raise Refused("the first send is not at its own step")
        if m is CARRIER and not (self.tunable and self.matching and self.step == TUNE_STEP and self.watts == O.SET_DW * self.seven
                                 and self.tries()):
            raise Refused("the tuner's carrier may not go out")
        if a.air and m is not CARRIER and not self.short and not (self.first and self.first["swr"] and self.first["swr"] < SWR_GO):
            raise Refused("no SWR under 2 was read at the first step")
        if self.guard is None or self.guard.lost():
            raise Refused("the watchdog is not running")
        if self.meters is None:
            raise Refused("no meter reading before the key-up")
        if uc.gap_left(self.ctx, GAP_S, self.clock() - self.t_gap)[0] > 0.001:
            raise Refused("another run keyed during the set-up: the 30 s gap starts again")

    def last_look(self):
        """After the last file is written and before TX lock goes off: the SWR trip, the TX timer, the power rows
        (power_rows(); Low power where the image has it), the other protections, the mode and TX lock read again, then the step, the frequency and the limits. Any of them changed
        stops the run. Then, and only here, the frames are let out."""
        for item, want in (self.keep | self.own).items():
            if self.k.item(item)[0] != want:
                raise Stop("a setting was changed at the radio", touched=True)
        self.look(0.0)
        self.k.granted = set(self.key_frames())

    def feed(self):
        """The rows the radio asks for and the next seven, each again after 0.3 s if it still asks."""
        want = self.push[SSTV_TX][2] if SSTV_TX in self.push else 0
        for row in range(want, min(want + 8, SSTV_ROWS)):
            if self.clock() - self.rows_t.get(row, -1.0) >= 0.3:
                self.rows_t[row] = self.clock()
                for x0 in (0, SSTV_PART):
                    self.k.send(SSTV_PUT, sstv_part(row, x0))

    def ptt(self):
        if self.ptt_t is not None and self.clock() - self.ptt_t >= PTT_EVERY_S:
            self.k.send(T.PTT, b"\x01")
            self.ptt_t = self.clock()

    def ended(self):
        """The send is over: the radio says so in the mode's own message, and has been receiving for the mode's quiet time."""
        if not self.keyed_any or self.on_t is not None or self.clock() - self.off_t < self.m.quiet:
            return False
        if self.m.kind == "ft8":
            return self.push.get(FT8_TX, (1,))[0] == 0
        if self.m.kind == "js8":
            return self.push.get(JS8_TX, (1,))[0] == 0
        return self.m.kind != "text" or uc.TEXT_STATE in self.push

    def slot_wait(self):
        """FT8, FT4 and JS8: to 2.5 s before the next slot, so TX lock is off no longer than it must be."""
        s = self.m.slot
        n = int((self.wall() + 3.5) // s) + 1
        self.parity, self.slot_at = n % 2, n * s
        self.look(max(0.0, n * s - 2.5 - self.wall()))

    def record(self):
        """--record: the sound card beside the send, from the slot's start where the mode has slots."""
        if self.a.record and self.rec is None and not self.short and (not self.m.slot or self.wall() >= self.slot_at):
            secs = int(self.m.max_s * (self.m.ups if self.m.kind == "js8" else 1)) + 3
            self.fig["sound"] = self.stem + ".wav"
            with contextlib.suppress(OSError):   # no recorder: the send goes on without a sound file
                self.rec = self.popen(["arecord", "-q", "-D", self.a.record, "-f", "S16_LE", "-r", "12000" if self.m.kind in ("ft8", "js8") else "48000",
                                   "-c", "1", "-d", str(secs), self.fig["sound"]], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                      stderr=subprocess.DEVNULL)
            if self.rec is None:
                self.rec, self.fig["sound"] = False, "arecord did not start"
        return False

    def free(self):
        self.read()
        if self.w[11] & 1 or self.st["flags"] & 1:
            raise Stop("the radio is transmitting and this run did not key it", touched=True)
        if self.st["flags"] & 6 or self.st["xit_hz"]:
            raise Refused("split, VFO B or XIT is on: turn it off at the radio first")

    def protections(self):
        want = uc.prot_want()
        for n in uc.PROTECTIONS:                 # the radio's own protections, on and as found or by default
            v, lo, hi, flags = self.k.setting(uc.TX_ITEMS[n])
            if not uc.prot_on(n, v, lo, hi, flags) or v != want[n]:
                raise Refused(f"{uc.PROTECTIONS[n]} reads {v}, not {want[n]}")
            self.keep[uc.ITEM + uc.TX_ITEMS[n]] = v

    def as_found(self):
        """The settings a run changes, as they are now; Refused where one could not be put back."""
        rows, low = power_rows(self.k)
        self.keep |= rows
        items = {"mode": MODE_ITEM, "tx_timer": uc.ITEM + uc.TX_ITEMS["tx_timer"], "tx_lock": uc.ITEM + uc.TX_ITEMS["tx_lock"]} \
            | ({"low_power": uc.ITEM + uc.LOW_POWER} if low else {})
        found = {n: self.k.item(i)[0] for n, i in items.items()}
        if self.tunable:                                 # set only when the tuner needs its carrier
            try:
                rows = {n: self.k.item(i)[0] for n, i in O.ROWS.items()}
                self.tunable = all(v in (0, 1) for v in rows.values())
            except rx.RadioRefused as e:
                if e.code != 3:
                    raise
                self.tunable = False
            if self.tunable:
                items, found = items | O.ROWS, found | rows
                self.seven = WATTS in self.keep and O.seven(self.k)      # by the radio's own words
        found |= {"hz": self.st["rx_hz"], "step": self.st["power_step"], "side": self.st["mode"]}
        if found["mode"] >= MODE_NONE:
            raise Refused("the radio is in a mode the Mode setting can't put back")
        self.fig["found"] = found
        try:                                             # before anything is set: after a kill a person puts it back from here
            write_whole(self.stem + ".found.json", json.dumps({
                "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(self.wall())), "settings": found,
                "power rows": {f"0x{i:04X}": self.keep[i] for i in (WATTS, POWER_BY) if i in self.keep}}, indent=1))
        except OSError as e:
            raise Refused(f"the settings found could not be written down ({type(e).__name__})") from None
        self.items, self.found = items, found

    def setup(self):
        k, a, m = self.k, self.a, self.m
        uc.step_limit()                          # its file read here, not in the first pass while keyed
        self.free()
        self.protections()
        self.as_found()
        self.set_item("tx_lock", 1)              # on for the whole set-up, whatever it was
        self.set_item("tx_timer", TIMER_S)
        if "low_power" in self.items:
            self.set_item("low_power", 1)        # the step as set, not the tuner's floor
        self.to_mode(m.row)
        if m.call and m.kind != "packet":
            was = self.radio_station()
            if was != " ".join(self.station):
                self.st_was = was                # put back at the end; empty when it held none
                k.request(FT8_STATION, " ".join(self.station).encode(), {FT8_STATION})
        if a.mode == "olivia":
            secs = olivia_secs(k.item(OLIVIA_ITEM)[0], self.text())
            if secs is None or secs > m.longest:
                raise Refused(f"the text takes {'a time not known' if secs is None else format(secs, '.0f') + ' s'} at the radio's Olivia pair, over {m.longest:.0f} s")
        self.set_clock()
        if a.mode == "cw":
            wpm = k.request(uc.TEXT_STATE_GET, b"\x01", {uc.TEXT_STATE})[1]
            if not wpm or cw_secs(self.text(), wpm) > m.longest:
                raise Refused(f"the text is longer than {m.longest:.0f} s at the keyer's {wpm} words a minute")
        self.rebase()
        self.side()
        if a.mode == "hell":
            self.say(f"Hell's tone is on {self.fig['signal_hz']} Hz")

    def side(self):
        """The sideband, by STATE, looked at in the set-up and before each key-up: FT8, FT4 and JS8 go out on USB alone, 3 kHz lower on LSB;
        Hell on either, on an antenna with its tone clear of theirs."""
        side = self.st["mode"]
        if self.m.kind in ("ft8", "js8") and side == 0:
            raise Refused(f"{self.a.mode} is on LSB in the radio, where it goes out 3 kHz lower: set USB for it at the radio first")
        if self.m.target == MODES["hell"].target:
            if side not in HELL_HZ:
                raise Refused("Hell is not on USB or LSB")
            tone = self.fig["signal_hz"] = self.a.hz + HELL_HZ[side]
            if self.a.air and any(lo - HELL_WIDE < tone < hi + HELL_WIDE for lo, hi in BUSY):
                raise Refused(f"Hell's tone would be on {tone} Hz, among FT8, FT4 or JS8: another dial")

    def to_mode(self, row):
        """The Mode row, the dial and the step, the row read back after the dial: a dial move picks the new band's side (docs/protocol.md 6)."""
        self.set_item("mode", row)
        for _ in range(2):
            self.k.state_set(hz=self.a.hz, **({"watts": self.watts} if self.watts else {"step": self.step}))
            self.sleep(0.3)
            if self.k.item(MODE_ITEM)[0] == row:
                return
            self.set_item("mode", row)
            self.sleep(0.3)

    def set_clock(self):
        if self.m.slot:
            self.k.request(T.FT8_CLOCK, struct.pack("<I", int(self.wall() * 1000) % rx.DAY_MS), {T.FT8_STATE})

    def rebase(self):
        """What the radio reads now is what this run set: any other value later is somebody's hand. The rows that follow what was set
        (the TX audio source follows the mode) come by themselves up to PUSH_S later: until then only the dial, mode, step and TX are
        watched, and last_look() reads this run's own rows again."""
        self.base, self.wary = None, False
        self.read()
        self.n0, self.left_dw = self.w[1], self.st["power_dw"] and self.left_dw
        self.base = {x: self.st[x] for x in ("rx_hz", "tx_hz", "mode", "power_step", "power_dw", "xit_hz")} | {"flags": self.st["flags"] & ~OWN_FLAGS}
        self.look(PUSH_S)
        self.wary = True

    def radio_station(self):
        """The FT8 station the radio holds, "" for none or an image without the row. Never logged or shown."""
        try:
            p = self.k.request(T.SET_GET, struct.pack("<H", STATION_ITEM), {T.SETTING})
        except rx.RadioRefused as e:
            if e.code != 3:
                raise
            return ""
        t = p[16:16 + p[15]].decode("ascii", "replace").strip() if len(p) > 16 else ""
        return t if re.fullmatch(r"(?=.*[0-9])[A-Z0-9/]{3,11}( [A-R]{2}[0-9]{2})?", t) else ""

    def set_item(self, name, value):
        self.own[self.items[name]] = value
        self.k.item(self.items[name], value)
        got = self.k.item(self.items[name])[0]
        if got != value:
            raise Refused(f"{name} was set to {value} and reads {got}")

    def send(self):
        """The send; on an antenna a short one at a low step before it, always, and the outside tuner's carrier when that needs it."""
        if self.a.air:
            self.match()
            self.ready(MODES[self.a.mode], self.a.step)
        self.one()

    def match(self):
        """Test sends until one reads an SWR under 2, the tuner's carrier before each but the first; NoSend when that is not to be."""
        while not self.test():
            why = "the radio's SWR trip ended the test send" if self.tripped else f"SWR {self.first['swr']:.2f} at step {self.step}"
            if not self.tunable:
                raise NoSend(f"{why}, and this image has no carrier for an outside tuner")
            if len(self.fig.get("tune", ())) >= O.TRIES:
                raise NoSend(f"{why} after {O.TRIES} carriers for the outside tuner")
            if not self.tries():
                raise NoSend(f"{why}, and {O.TRIES} carriers in the last hour on this band, or {TRIES_FILE} can't be read")
            self.tune()
            self.ready(MODES[self.a.mode], self.low, short=True)

    def test(self):
        """The first send, cut short: whether it read an SWR under 2. Off the tuner's bands anything else is a stop for good, and
        everywhere no reading is."""
        with contextlib.suppress(Unmatched):
            self.one()
        self.settle()
        f = self.fig
        self.first = f["first"] = {k: f[k] for k in ("step", "watts", "swr", "pa_c", "supply_v", "keyups", "keyed_s", "utc")}
        if f["swr"] is None and not self.tripped:
            raise Stop(self.no_swr())
        raw = self.w[4] * 100 / (self.w[10] >> 16 or 100)
        if raw < AIR_READ_MW and not self.tripped:       # the detector's rest level, or a filler
            raise Stop(f"no true SWR was read at step {self.step}: the test's record holds {raw / 1000:.2f} W uncorrected, and it takes {AIR_READ_MW / 1000}")
        good = not self.tripped and f["swr"] < SWR_GO
        if not good and not self.matching:
            raise Stop(f"SWR {f['swr']:.2f} at step {self.step}")
        return good

    def tries(self):
        """Whether the band has a carrier left in the hour. A record that can't be read has none."""
        try:
            return len(O.tries(self.tries_file, band_of(self.a.hz), self.wall())) < O.TRIES
        except (OSError, ValueError):
            return False

    def tune(self):
        """One carrier for the outside tuner, from FM on the send's own dial (outside_tune.py). What it did is in the record; whether the
        tuner matched only the next test send says."""
        self.wary = False
        for n, v in O.WANT.items():
            self.set_item(n, v)
        try:
            self.ready(CARRIER, TUNE_STEP, watts=O.SET_DW * self.seven)
        except rx.RadioRefused as e:
            if not self.seven or e.code != 3:
                raise
            raise NoSend(f"the radio doesn't take {O.SET_DW / 10:g} W for the tuner's carrier") from None
        try:
            got = O.carrier(self, Stop, Unmatched)
        except O.NotStarted as e:
            raise NoSend(str(e)) from None
        got["set"] = f"{self.watts / 10:g} W" if self.watts else f"step {self.step}"
        self.fig.setdefault("tune", []).append(got)
        self.say(f"the tuner's carrier, set at {got['set']}: {got['seconds']:.2f} s, SWR {got['swr'] or 'not read'} at its end, {got['watts']:.2f} W, PA {got['pa_c']} C, "
                 f"{got['supply_v']} V, ended by {got['ended']}")

    def settle(self, ups=None):
        """After a key-up another may follow: unkeyed, TX lock on, nothing caught on the way and no signal, the radio read again and
        within every limit; a high SWR in a test or a carrier is only noted. Until then hot stays set: a stop here sends every
        stop again. ups: the key-ups there must have been."""
        self.watching = False
        self.guard.beat("out")
        if not self.unkey():
            raise Stop("the unkey was not confirmed")
        if not self.lock_on():
            raise Stop("TX lock did not go on")
        if self.dropped:
            self.sleep(0.5)                      # a trip's reason may land after TX drops
        for f in (self.after_unkey, self.check):
            with contextlib.suppress(Unmatched):
                f()
        signalled()
        if ups is not None and self.w[1] - self.n0 != ups:
            raise Stop(f"{self.w[1] - self.n0} key-ups counted, not {ups}", touched=True)
        if self.dropped and not self.tripped:
            raise Stop(self.dropped)
        self.hot = False
        self.guard.beat("rest")
        self.log_out()
        with contextlib.suppress(OSError):
            uc.gap_mark(self.ctx, False)

    def ready(self, m, step, short=False, watts=0):
        """The next key-up's mode and power, a fresh account of it, and the gap since the last one. watts: for the 7 W carrier, in place of
        the step; a step sent alone ends them (docs/protocol.md, Watts or a step). may_key() and last_look() read both back."""
        was, self.m, self.step, self.short, self.wary, self.watts = self.m, m, step, short, False, watts
        if WATTS in self.keep:
            self.own[WATTS] = watts
        self.left_dw = watts or self.left_dw
        f = self.fig
        f |= {"step": step, "watts": 0.0, "swr": None, "keyups": 0, "keyed_s": 0.0}
        if m.row != was.row:
            self.to_mode(m.row)
            self.set_clock()
        else:
            self.k.state_set(step=step)
            self.sleep(0.3)
        self.keyed_any, self.push, self.rows_t = False, {}, {}
        self.dropped, self.tripped = "", False
        self.fresh, self.high, self.swr_t = [], 0, None
        f.pop("swr_record", None)
        self.on_t = self.first_t = self.off_t = self.tstate = self.fwd_t = None
        self.t_gap = self.t_open = self.clock()
        self.rebase()
        while uc.gap_left(self.ctx, GAP_S, self.clock() - self.t_gap)[0] > 0.001:
            self.look(1.0)

    def unlock(self):
        """The last looks, the stop file, then TX lock off. From here to settle() every way out sends the stops."""
        self.look(0.0)
        self.may_key()
        what = "the tuner's carrier" if self.m is CARRIER else self.a.mode
        try:
            self.stop_write(f"mode_send, pid {os.getpid()}, has {what} on the air at {self.a.hz} Hz, or was cut off there")
            if self.m is CARRIER:                        # counted before it: a run cut off in it has used it
                uc.live_only(self.tries_file, self.ctx)
                O.note(self.tries_file, band_of(self.a.hz), self.wall(), "mode_send")
        except OSError as e:
            raise Refused(f"the stop file can't be written ({type(e).__name__})") from None
        uc.gap_mark(self.ctx, True)
        self.log_hold()                                  # the last of the disk before the unkey
        self.last_look()
        self.guard.beat("send")
        self.hot = self.sent = True
        self.set_item("tx_lock", 0)
        self.k.inbox.clear()
        self.fig["utc"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(self.wall()))
        self.watching = True                             # from here a beat means the limits were looked at

    def one(self):
        """TX lock off, the send, its end; the caller unkeys and locks whatever happens here."""
        m = self.m
        if m.slot:
            self.slot_wait()
        self.unlock()
        if not m.slot:
            self.record()
        for mtype, p in self.key_frames():
            signalled()
            if mtype == T.PTT:
                self.feed()                      # the picture's first rows, before the PTT
                self.look(0.0)
                self.ptt_t = self.clock()
            self.k.send(mtype, p)
        if not self.look(m.wait, lambda: self.record() or self.keyed_any):
            raise Stop(f"the radio did not key in {m.wait:.0f} s")
        if m.slot:
            self.fig["slot_s"] = round(self.wall() - (self.clock() - self.first_t) - self.slot_at, 2)      # the key-up, from the slot's start
        if self.short:                           # cut, whatever is left of the message: between() unkeys next
            self.look(AIR_FIRST_S, lambda: self.dropped or self.clock() - self.first_t >= AIR_FIRST_S or self.ended())
        elif m.kind == "sstv":
            self.look(m.max_s + 1, lambda: self.push.get(SSTV_TX, (2,))[0] >= 3 or self.on_t is None)
            done = self.push.get(SSTV_TX, (0,))[0] == 3
            self.fig["late_rows"] = self.push.get(SSTV_TX, (0,) * 5)[4]
            if not done:
                raise Stop("the picture ended before its last row")
        elif not self.look(m.max_s * m.ups + 35.0 * (m.ups - 1), lambda: self.record() or self.ended()):
            raise Stop("the radio never said the send was over")
        elif m.kind == "text" and self.a.mode != "cw" and self.push[uc.TEXT_STATE] != 0:
            raise Stop("the radio dropped the text")
        if self.a.air and self.fig["swr"] is None and not self.dropped:
            raise Stop(self.no_swr())
        self.fig["ended"] = "by itself" if m.kind != "sstv" else "the picture's last row, then our PTT off"

    # --- the way out ------------------------------------------------------------------------------------------
    def log_hold(self):
        try:
            if isinstance(self.log, HeldLog):
                self.log.hold()
        except Exception as e:                           # noqa: BLE001
            self.log_bad = self.log_bad or type(e).__name__

    def log_out(self):
        """The frames kept in memory during a send, to the disk; never raises."""
        try:
            if isinstance(self.log, HeldLog):
                self.log.let_go()
        except Exception as e:                           # noqa: BLE001
            self.log_bad = self.log_bad or type(e).__name__

    def stop_write(self, text):
        uc.live_only(self.stop_file, self.ctx)
        write_whole(self.stop_file, text + "\n")

    @unbroken
    def unkey(self):
        """Every stop there is, again and again until the record and STATE both read receive twice running. A dead port is
        opened again, without asking for control: a stop needs none."""
        self.ptt_t, self.wary = None, False
        if self.k is not None:
            self.k.granted = set()
        end, off = self.clock() + UNKEY_S, 0
        while self.clock() < end:
            try:
                if self.k is None:
                    self.open(control=False)
                for mtype, p in STOPS:
                    self.k.send(mtype, p)
                was, self.hot = self.hot, False          # its pushes and errors no longer matter; a slow answer may come
                base, self.base = self.base, None
                try:
                    self.read()
                finally:
                    self.hot, self.base = was, base
                off = 0 if self.w[11] & 1 or self.st["flags"] & 1 else off + 1
                if off >= 2:
                    return True
            except BaseException as e:                   # noqa: BLE001  whatever fails here, the unkey goes on
                self.caught.append(str(e) or type(e).__name__)
                off = 0
                self.close()
                self.sleep(0.2)
        return False

    @unbroken
    def lock_on(self, control=True):
        """TX lock on, read back; whether it is."""
        for _ in range(3):
            try:
                self.own[self.items["tx_lock"]] = 1
                if self.k is None:
                    self.open(control=control)
                self.k.item(self.items["tx_lock"], 1)
                if self.k.item(self.items["tx_lock"])[0] == 1:
                    return True
            except rx.RadioRefused as e:
                self.caught.append(str(e))
                if e.code != 4 or not control:           # 4: listen-only, after the unkey opened the port again
                    continue
                self.close()
            except BaseException as e:                   # noqa: BLE001
                self.caught.append(str(e) or type(e).__name__)
                self.close()
                self.sleep(0.2)
        return False

    def after_unkey(self):
        """After an unkey and TX lock: Stop when a signal came, when either went on past anything, or when the radio's record
        of the send, read again, shows a trip or is over a limit."""
        signalled()
        if self.caught:
            raise Stop(f"the unkey or TX lock did not go through at once: {self.caught[0]}", touched=True)
        was, self.hot = self.hot, False          # the send's late pushes no longer matter; a slow answer may come
        try:
            self.read()                          # a trip's reason may land after TX drops
        finally:
            self.hot = was
        if self.w[1] > self.n0:
            self.radio_record()
        signalled()

    @unbroken
    def put_back(self):
        """What the set-up changed, as found and read back; TX lock stays on. What did not go back. A link lost here ends it:
        nothing more is sent, and link_gone says so."""
        bad, lost = [], (rx.LinkLost, OSError)
        if self.st_was is not None:                      # first: it holds the call sign
            try:
                self.k.request(FT8_STATION, self.st_was.encode(), {FT8_STATION})
                if self.radio_station() != self.st_was:
                    bad.append(STATION_LEFT)
            except BaseException as e:                   # noqa: BLE001
                bad.append(STATION_LEFT)
                self.link_gone = isinstance(e, lost)
        for n in ("mode", "low_power", "tx_timer", "hold_tune", "own_tuner"):
            if n not in self.items or n in O.ROWS and self.items[n] not in self.own:     # the tuner's rows: only when this run set them
                continue
            try:
                if not self.link_gone:
                    self.set_item(n, self.found[n])
                    continue
            except BaseException as e:                   # noqa: BLE001
                self.link_gone = isinstance(e, lost)
            bad.append(n)
        if self.link_gone:
            return bad + [n for n in ("hz", "step") if n not in bad] + self.raised()
        try:                                             # after the mode, which may move the dial, as the dial the mode
            for _ in range(2):
                self.k.state_set(hz=self.found["hz"], step=self.found["step"])
                self.sleep(0.3)
                if self.k.item(MODE_ITEM)[0] == self.found["mode"]:
                    break
                self.set_item("mode", self.found["mode"])
                self.sleep(0.3)
            st = self.k.state()
            now = {"hz": st["rx_hz"], "step": st["power_step"], "mode": self.k.item(MODE_ITEM)[0], "side": st["mode"]}
            bad += [n for n, v in now.items() if v != self.found[n] and n not in bad]
            if WATTS in self.own:                        # a step ends them
                self.left_dw = self.k.item(WATTS)[0]
            bad += self.raised()
        except BaseException as e:                       # noqa: BLE001
            self.link_gone = isinstance(e, lost)
            bad += [n for n in ("hz", "step", "mode") if n not in bad] + self.raised()
        return bad

    def raised(self):
        """What to say while the power is, or may be, still the carrier's."""
        return [f"THE POWER, still {self.left_dw / 10:g} W for the tuner's carrier: set a step"] if self.left_dw else []

    def body(self):
        self.t_gap = self.clock()                # a record that can't be read counts from here
        uc.gap_wait(self.ctx, GAP_S)
        ack = self.open()
        self.t_open = self.clock()
        if not ack["caps"] & CAPS[self.m.cap]:
            raise Refused("this image's link has no message that sends this mode")
        caps2 = ack.get("caps2") or 0
        if CAPS2.get(self.a.mode, 0) & ~caps2:
            raise Refused(f"this image can't send {self.a.mode}")
        near = others_on(self.port)
        if near:
            raise Refused(f"another program has the port open (pid {near[0]}): after a kill it would keep the send going")
        if self.a.air:
            self.step = self.fig["step"] = self.low = air_steps(band_of(self.a.hz), self.m.level)[0]
            self.short = True
            self.tunable = band_of(self.a.hz) in TUNE_BANDS and bool(caps2 & O.CAP2_TUNE)
            self.tries_file = os.path.join(os.path.dirname(self.stop_file), TRIES_FILE)
        self.setup()
        if self.new_guard is None:
            raise Refused("a made-up radio needs a made-up watchdog")
        self.guard = self.new_guard(self.a.port, self.stop_file, self.note_file, longest_s(self.m))
        self.send()

    def go(self):
        """The whole run: (exit code, the last line, whether the unkey and TX lock were both read back).
        A signal raises once in a run (on_signal), so the outer except catches one that comes while the inner ones work. A send
        that went well but whose unkey did not, or that a signal came to at any time, is a stop too: the stop file stays."""
        end = None                               # why, touched, control, code
        try:
            try:
                self.body()
            except NoSend as e:
                end, self.none = (str(e), False, True, 0), True
            except Stop as e:
                end = str(e), e.touched, e.control, 2
            except (Refused, rx.Refused, rx.RadioRefused, uc.Stop) as e:
                end = str(e), False, True, 2 if self.sent else 3
            except (rx.LinkLost, OSError) as e:
                end = f"the USB link was lost ({type(e).__name__})", True, True, 2
            except Exception as e:                       # noqa: BLE001  a fault in this script
                end = f"the run was ended ({type(e).__name__})", False, True, 2
            hold_signals()
        except BaseException as e:                       # noqa: BLE001  a signal
            hold_signals()
            end = end or (f"the run was ended ({type(e).__name__})", False, True, 2)
        why, touched, control, code = end or ("", False, True, 0)
        self.watching = self.wary = False
        off = lock = True
        if self.hot:
            with contextlib.suppress(BaseException):
                self.guard.beat("out")
            off = self.unkey()
            self.hot = False
            lock = self.lock_on(control)
            if off and lock:
                with contextlib.suppress(BaseException):
                    self.guard.beat("rest")
            if off:                                      # the disk after TX lock and the guard's word
                with contextlib.suppress(BaseException):
                    uc.gap_mark(self.ctx, False)
            if code == 0 and off and lock:
                try:
                    self.after_unkey()
                except Stop as e:
                    why, touched, code = str(e), e.touched, 2
        elif self.found:                                 # a touch too: TX lock may be what was changed
            lock = self.lock_on(control)
        if self.rec:
            with contextlib.suppress(BaseException):
                self.rec.terminate()
                self.rec.wait(1)
        bad = []
        if self.found and not touched and self.k is not None:
            bad = self.put_back()
        elif self.found:
            bad = ["left as they are: frequency, mode, step, TX timer" + ", Low power" * ("low_power" in self.items)
                   + ", Hold TUNE, the radio's own tuner" * (O.ROWS["own_tuner"] in self.own)] + self.raised() + [STATION_LEFT] * (self.st_was is not None)
        self.close(clean=off and lock)
        if code == 0 and SIGNALS.got:            # while the settings went back
            why, code = f"the run was ended (signal {SIGNALS.got[0]})", 2
        if code == 0 and self.link_gone:
            why, code = "the USB link was lost while the settings went back", 2
        if code == 0 and not self.none and self.w is not None and not self.fig["watts"]:
            bad.append("no forward power was read")
        if code == 0 and not self.none and self.fig["swr"] is None:
            bad.append("no SWR was read")
        if code == 0 and (bad or self.none):
            code = 1
        if not off:
            code = 2
            why += f"; UNKEY NOT CONFIRMED in {UNKEY_S:.0f} s: turn the radio off"
        if not lock:
            code = max(code, 1) if code != 3 else 3
            bad.append("TX LOCK NOT CONFIRMED ON")
        self.fig["ended"] = why or self.fig["ended"]
        self.fig |= {"exit": code, "unkeyed": off, "tx_lock_on": lock, "not_put_back": bad}
        head = {0: "SENT", 1: "NO SEND" if self.none else "SENT, with something off", 2: "STOPPED", 3: "REFUSED"}[code]
        if self.log_bad:
            bad.append(f"the frames log is not whole ({self.log_bad})")
        f = self.fig
        self.unsafe = not off or not lock and control    # what the guard has to go on with; control taken back: a person is there
        return code, (f"{head} {f['mode']} {f['hz']} Hz step {f['step']}: {f['ended']}; {f['keyed_s']} s, {f['watts']:.2f} W, "
                      f"SWR {'not measured' if not f['swr'] else format(f['swr'], '.2f')}, PA {f['pa_c']} C, {f['supply_v']} V"
                      + (f"; {', '.join(bad)}" if bad else "")), off and lock


STATION_LEFT = "the radio's FT8 station still holds the call sign"


def a_whole(m):
    """CW keys once a word or so with break-in: its longest is the whole send's, not one key-up's."""
    return m.ups > 1 and m.kind == "text"


def plan(a, station):
    """Everything that can be refused without the radio."""
    m = MODES.get(a.mode)
    if m is None:
        raise Refused(f"no mode {a.mode!r} in the table")
    band = band_of(a.hz, m.wide)
    if band is None or band not in m.bands:
        raise Refused(f"{a.hz} Hz with {m.wide} Hz each side is not in a band {a.mode} is sent on here: {', '.join(m.bands)}")
    if not 1 <= a.step <= STEP_MAX:
        raise Refused(f"the step is 1 to {STEP_MAX}")
    if m.max_s >= TIMER_S:
        raise Refused("this mode's longest send is over the TX timer")
    most = HELL_MAX if a.mode == "hell" else TEXT_MAX
    if a.text is not None and (len(a.text) > most or not re.fullmatch(r"[A-Za-z0-9 /]+", a.text) or not a.text.strip()):
        raise Refused(f"--text takes up to {most} letters, digits, spaces and /")
    said = re.sub(r"[ /]", "", (a.text or "").upper())
    if station is not None and any(re.sub("/", "", x) in said for x in station):
        raise Refused("--text holds the station file's call sign or grid: it is added by itself, and the process list shows --text")
    if m.call and station is None:
        raise Refused(f"{a.mode} needs a call sign: --station FILE")
    if a.air and station is None:
        raise Refused("on an antenna every send carries the call sign: --station FILE")
    if a.air and m.kind == "sstv":
        raise Refused("the test picture carries no call sign: sstv is for --bench only")
    if not a.bench and band in BENCH_BANDS and a.key:
        raise Refused(f"{band} is for --bench only")
    if a.air:
        first, top = air_steps(band, m.level)
        if a.step > top:
            raise Refused(f"on an antenna the highest step on {band} in {a.mode} is {top}, about {AIR_TOP_W:.0f} W on the owner's meter or less")
        if first is None:
            raise Refused(f"by the readings so far no step on {band} in {a.mode} reads a true SWR at {AIR_LOW_W:.0f} W or less: no first send on an antenna")
        if a.step < first:
            raise Refused(f"step {a.step} reads no true SWR on {band}: on an antenna {first} to {top}")
        if band not in TUNE_BANDS:
            raise Refused(f"on an antenna only on {' and '.join(TUNE_BANDS)}")
    text = (a.text or "TEST TEST") + (" DE {0} {0}".format(station[0]) if station else "")
    if m.kind == "text" and a.mode != "cw" and (text_secs(a.mode, text) or 0) > m.longest:
        raise Refused(f"the text may take longer than {m.longest:.0f} s" + f", {HELL_MAX} characters with the call sign" * (a.mode == "hell"))
    if m.kind == "packet":
        ax25(station[0], b"")
    return band


def blocked(stop):
    """Why no keyed run may start, or None."""
    if os.path.exists(stop):
        return f"the last run stopped: look at the radio and its record, then delete {stop}"
    found = os.path.join(uc.KEY_DIR, uc.FOUND_RECORD)
    if os.path.exists(found):
        return f"usbctl.py left the radio's settings not put back: {found}"
    return None


def in_git(path):
    """In a git work tree: a sound file there holds the call sign as sent, and could be committed."""
    path = os.path.realpath(path)
    while path != os.path.dirname(path):
        if os.path.exists(os.path.join(path, ".git")):
            return True
        path = os.path.dirname(path)
    return False


def parser():
    p = argparse.ArgumentParser(prog="mode_send", description="One mode sent over the USB link. A dry run without --key.")
    p.add_argument("mode", choices=sorted(MODES))
    p.add_argument("--hz", type=int, required=True, help="the dial")
    p.add_argument("--step", type=int, required=True, help=f"the power step, 1 to {STEP_MAX}")
    p.add_argument("--text", help="cw, rtty, psk31, olivia, hell, packet: the text, before the call sign")
    p.add_argument("--station", metavar="FILE", help="a file with CALL= and GRID= lines")
    p.add_argument("--port", default="/dev/ttyACM0")
    p.add_argument("--run", metavar="DIR", help="where the records go")
    p.add_argument("--record", metavar="DEVICE", help="also record this sound device (arecord -L lists them)")
    p.add_argument("--key", action="store_true", help="key the radio")
    w = p.add_mutually_exclusive_group()
    w.add_argument("--bench", action="store_true", help="a load is on the HF port")
    w.add_argument("--air", action="store_true", help="an antenna is on the HF port")
    return p


def main(argv=None, **kw):
    a = parser().parse_args(argv)
    out = kw.get("out") or sys.stdout
    try:
        station = read_station(a.station) if a.station else None
        band = plan(a, station)
        m = MODES[a.mode]
        if not a.key:
            who, how = READERS[a.mode]
            print(f"DRY {a.mode} on {band}, {a.hz} Hz, step {a.step}: Mode row {m.row}, at most {m.max_s:.1f} s keyed"
                  f"{' in each of up to ' + str(m.ups) + ' frames' if m.kind == 'js8' else ''}, call sign "
                  f"{'from the file' if station else 'none'}; read it with {who}: {how}. No port was opened.", file=out)
            return 0
        if not (a.bench or a.air) or not a.run:
            raise Refused("--key needs --run DIR, and --bench or --air: what is on the HF port")
        if in_git(a.run):
            raise Refused("--run is inside a git work tree: a sound file there would hold the call sign")
        stop = os.path.join(uc.KEY_DIR, STOP_FILE)
        if blocked(stop):
            raise Refused(blocked(stop))
    except Refused as e:
        print(f"REFUSED {a.mode}: {e}", file=out)
        return 3
    new_signals()
    for s in CATCH:
        with contextlib.suppress(ValueError, OSError):   # not the main thread (a test's); a signal libc keeps
            signal.signal(s, on_signal)
    try:
        os.makedirs(a.run, exist_ok=True)
        stem = os.path.join(a.run, f"{a.mode}-{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}")
        with rx.RL.hold(f"mode_send {a.mode}"):
            why = blocked(stop)                          # again: a run this one waited for may have stopped
            if why:
                raise Refused(why)
            code, line = keyed_run(a, station, stem, stop, kw)
    except (rx.RL.Busy, Refused, OSError) as e:          # keyed_run() raises only before its first frame
        print(f"REFUSED {a.mode}: {e}", file=out)
        return 3
    with contextlib.suppress(OSError):
        print(line, file=out, flush=True)
    return code


def keyed_run(a, station, stem, stop, kw):
    """One run under the lock: the send and its unkey and TX lock, then the record, then the stop file, each whatever
    happened to the one before; the guard is let go last."""
    log = HeldLog(open(stem + ".frames.jsonl", "w"))
    s = Sender(a, station, log, **kw)
    s.stem, s.stop_file, s.note_file = stem, stop, stem + ".guard.txt"
    code, line, safe = s.go()
    disk = s.log_bad
    try:
        log.close()
    except BaseException as e:                           # noqa: BLE001
        disk = disk or type(e).__name__
    try:
        write_whole(stem + ".json", json.dumps(s.fig, indent=1))
    except BaseException as e:                           # noqa: BLE001
        disk = disk or type(e).__name__
        line += "; THE RECORD WAS NOT WRITTEN"
    if disk and code != 3:
        code = 2
        line += f"; the disk or the log failed ({disk})"
    if code in (0, 1) and safe:
        with contextlib.suppress(OSError):
            os.remove(stop)
    elif code != 3:
        line += f"; the next run waits for {stop} to be deleted"
        with contextlib.suppress(BaseException):         # what was written before the key-up is still there
            s.stop_write(line)
    if s.guard is not None:
        with contextlib.suppress(BaseException):
            s.guard.beat("over" if s.unsafe else "done")
    return code, line


if __name__ == "__main__":
    sys.exit(main())
