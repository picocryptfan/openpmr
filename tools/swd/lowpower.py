"""The radio's Low power row (store id 996) on while a test tool keys, and put back after it.

With the row off, an image with the tuner floor drives a step under the band's tuner floor at the floor: a tool that
asks for step 1 would key at up to step 14, about 4 W. LowPower(port, who, say) turns the row on over the link and
reads it back; leaving the block puts the old value back and reads it, whatever ended it (SIGTERM and SIGHUP too). An
image without the row has no floor and goes on as it is.
The value to put back is on the disk before the radio changes, in usbctl's own file, so a run that lost the radio says
so at its end and at the next start, and either tool's next run puts it back."""
import contextlib
import json
import os
import pwd
import signal
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import link as linkpy  # noqa: E402

LOW_POWER = 0x4000 + 996          # a settings row's item id is 0x4000 + its store id (docs/protocol.md)
LIVE_KEY_DIR = os.path.join(pwd.getpwuid(os.getuid()).pw_dir, ".local", "state", "openpmr")   # usbctl.py's KEY_DIR
RECORD = "usbctl-low-power"       # usbctl.py's LOW_RECORD, one file for every tool: {"was": 0 or 1, ...}
BACK_TRIES, BACK_WAIT_S = 2, 3.0
TRANSMITTING = 1                  # STATE flags bit 0


class Failed(Exception):
    """The row could not be turned on or read: nothing may be keyed."""


def record_path():
    """OPENPMR_KEY_DIR names another folder for the tests; a test never uses the machine's own."""
    d = os.environ.get("OPENPMR_KEY_DIR") or LIVE_KEY_DIR
    if "PYTEST_CURRENT_TEST" in os.environ and os.path.realpath(d) == os.path.realpath(LIVE_KEY_DIR):
        raise Failed("a test never uses the machine's own %s" % LIVE_KEY_DIR)
    return os.path.join(d, RECORD)


def mark():
    """The value an earlier run turned on and did not put back; None when there is none."""
    f = record_path()
    if not os.path.exists(f):
        return None
    try:
        with open(f) as h:
            v = json.load(h)["was"]
    except (OSError, ValueError, KeyError, TypeError):
        v = 0                     # cut short: off is the firmware's default
    return v if v in (0, 1) else 0


def left_on():
    """The line for a start that finds the row left on by an earlier run, or None."""
    return None if mark() is None else (
        "!!! an earlier run left LOW POWER ON and could not put it back (%s) !!!" % record_path())


class LowPower:
    def __init__(self, port, who, say=print):
        self.port, self.who, self.say = port, who, say
        self.was = None           # the value to put back, None when there is nothing to
        self.has_row = None       # the image has the row
        self.lost = ""            # the loud line when it could not be put back
        self._old = {}

    def __enter__(self):
        def stop(signum, frame):
            raise SystemExit(128 + signum)
        for s in (signal.SIGTERM, signal.SIGHUP):
            self._old[s] = signal.signal(s, stop)
        try:
            self._on()
        except BaseException as e:
            self._leave()
            if isinstance(e, (linkpy.LinkError, linkpy.PortClosed, OSError)):
                raise Failed("the Low power row could not be turned on: %s" % e) from e
            raise
        return self

    def __exit__(self, *exc):
        self._leave()
        return False

    def state(self):
        """The radio's STATE now, its power_step the step in use; Failed when it can't be read."""
        try:
            with linkpy.session(self.port, control=False) as k:
                s = k.state()
        except (linkpy.LinkError, linkpy.PortClosed, OSError) as e:
            raise Failed("the radio's STATE could not be read: %s" % e) from e
        if s is None:
            raise Failed("the radio sent no STATE")
        return s

    def steps_only(self):
        """Failed when the power is set in watts, or can't be read: STATE's step is then not what the radio drives at."""
        try:
            with linkpy.session(self.port, control=False) as k:
                why = k.watts_why()
        except (linkpy.LinkError, linkpy.PortClosed, OSError) as e:
            why = "Power in watts could not be read: %s" % e
        if why:
            raise Failed(why)

    def _on(self):
        found, line = mark(), left_on()
        if line:
            self.say(line)
        with linkpy.session(self.port) as k:
            v = k.setting(LOW_POWER)
            self.has_row = v is not None
            if v is None:
                self.say("Low power row: none in this image")
                return
            was = v if found is None else found
            if v == 1 and was == 1:
                self.say("Low power is on, as found")
                return
            f = record_path()
            os.makedirs(os.path.dirname(f), exist_ok=True)
            with open(f + ".tmp", "w") as h:
                json.dump({"was": was, "at": time.time(), "row": self.who}, h)
                h.flush()
                os.fsync(h.fileno())
            os.replace(f + ".tmp", f)
            self.was = was
            k.setting(LOW_POWER, 1)
            back = k.setting(LOW_POWER)
        if back != 1:
            raise Failed("Low power read back %s, not on: a low step would drive at the tuner's lowest" % back)
        self.say("Low power turned on and read back; %s goes back at the end" % ("on" if was else "off"))

    def _leave(self):
        for s in (signal.SIGTERM, signal.SIGHUP):       # a stop now can't leave the row half put back
            signal.signal(s, signal.SIG_IGN)
        try:
            self._back()
        finally:
            for s, h in self._old.items():
                signal.signal(s, h)

    def _back(self):
        """Never while the radio transmits: with the row off, a radio keyed at step 1 would go up to the floor."""
        if self.was is None:
            return
        why = ""
        for i in range(BACK_TRIES):
            if i:
                time.sleep(BACK_WAIT_S)
            try:
                with linkpy.session(self.port) as k:
                    s = k.state()
                    if s is None or s["flags"] & TRANSMITTING:
                        why = "the radio is transmitting" if s else "the radio sent no STATE"
                        continue
                    k.setting(LOW_POWER, self.was)
                    back = k.setting(LOW_POWER)
                if back == self.was:
                    with contextlib.suppress(FileNotFoundError):
                        os.remove(record_path())
                    self.say("Low power put back %s and read back" % ("on" if self.was else "off"))
                    self.was = None
                    return
                why = "it read back %s" % back
            except Exception as e:
                why = "%s: %s" % (type(e).__name__, e)
        self.lost = ("!!! LOW POWER IS STILL ON, it was %s before this run (%s): set it back in the radio's Power menu, "
                     "or run this again with the radio back !!!" % ("on" if self.was else "off", why))
        self.say(self.lost)
