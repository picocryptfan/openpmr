"""A test never reaches a real radio: the one place the radio tools ask which program or port to use.

On 23 Dec 2026 a test wrote the flash of a real radio: its stand-in openocd's folder had gone, and the
next openocd on PATH was the real one. So in a test (in_test) nothing is looked up on PATH. A probe
program is only a stand-in, named by its full path in OPENPMR_TEST_<NAME> (OPENPMR_TEST_OPENOCD), and a
serial port is only a pty. Anything else is Refused, before anything starts. Outside a test the lookups
are as they were: the first openocd on PATH, which on a guarded computer is its own script in
/usr/local/bin that wants OPENPMR_PROBE=yes and then runs the real one. The tools pass their whole
environment on, so set it on the command that is meant for the radio.

What makes a test: a mark in the environment (MARKS; every test folder's conftest.py calls mark_children,
so each process a test starts carries one, a rebuilt environment too), pytest in this process, or pytest or
a mark in a process above this one. That last look needs Linux's /proc. Where there is none (macOS, Windows)
and no mark is seen, the guard can't tell, and everything is refused as in a test until OPENPMR_REAL=1 says
that this command is meant for the real radio. A mark wins over OPENPMR_REAL.

It guards against accidents, not intent. A stand-in is known by the text of its script, so one written to
start the real program under another name passes, and a test that takes the mark and pytest away itself
isn't seen.
"""

import os
import re
import shutil
import subprocess
import sys

# What a stand-in's script must hold; any other program's stand-in is a script ("#!"), never a binary.
STANDIN_MARK = {"openocd": b"standin_openocd.py"}
# The one script that may start the real openocd in a test: these two lines whole, nothing else. openocd keeps the first
# adapter it is given, so the dummy one ahead of every argument means no probe is ever opened (review-342-5 medium 3).
DUMMY_ADAPTER = {"openocd": rb'#!/bin/sh\nexec /[\w./+-]*openocd -c "adapter driver dummy" "\$@"\n'}
MARKS = ("PYTEST_CURRENT_TEST", "PYTEST_VERSION", "OPENPMR_TEST")   # pytest sets the first two, a test's own rig and mark_children the third
REAL = "OPENPMR_REAL"
PROC = "/proc"


class Refused(Exception):
    """In a test, and what it asked for could reach a real device."""


def _is_pytest(argv):
    """pytest, py.test, python -m pytest (-Impytest too) or .../pytest/__main__.py as one of the arguments."""
    return any(os.path.basename(a) in ("pytest", "py.test") or re.fullmatch(r"-[A-Za-z]*mpytest", a)
               or a.endswith("/pytest/__main__.py") for a in argv)


def _read(pid, name):
    try:
        with open(os.path.join(PROC, str(pid), name), "rb") as f:
            return f.read()
    except OSError:                      # ended, another user's, or no /proc on this system
        return b""


def _under_pytest():
    """A process above this one is pytest, or was itself started in a test: so a tool started while pytest
    imports a test file, or with its environment emptied, is still in a test. Linux only (/proc)."""
    pid, seen = os.getppid(), set()
    while pid > 1 and pid not in seen:
        seen.add(pid)
        if _is_pytest([a.decode(errors="replace") for a in _read(pid, "cmdline").split(b"\0")]):
            return True
        if any(e.startswith(m.encode() + b"=") and len(e) > len(m) + 1
               for e in _read(pid, "environ").split(b"\0") for m in MARKS):
            return True
        up = re.search(rb"^PPid:\s*(\d+)", _read(pid, "status"), re.M)
        pid = int(up.group(1)) if up else 0
    return False


def _seen():
    """A test is seen: pytest runs this process or a process above it, or the environment says so (MARKS)."""
    return bool(any(os.environ.get(m) for m in MARKS) or "pytest" in sys.modules or _under_pytest())


def _blind():
    """No /proc to look above this process in, and nobody said that this command is for the real radio."""
    return os.environ.get(REAL) != "1" and not _read(os.getpid(), "status")


def in_test():
    """In a test, or where it can't be told whether this is one."""
    return _seen() or _blind()


def _refused(why):
    if _seen():
        return Refused("in a test, and " + why)
    return Refused("can't tell on this system whether this is a test (for the real radio, set %s=1 on this command), "
                   "and %s" % (REAL, why))


def mark_children():
    """For a test folder's conftest.py: this process and every process it starts carry a mark, one given an
    environment of its own too, and none carries OPENPMR_REAL from the shell pytest was started in."""
    os.environ["OPENPMR_TEST"] = "1"
    os.environ.pop(REAL, None)
    real = subprocess.Popen.__init__
    if getattr(real, "marks", False):
        return

    def init(self, *args, **kw):
        if kw.get("env") is not None:
            kw["env"] = dict(kw["env"], OPENPMR_TEST="1")
        real(self, *args, **kw)
    init.marks = True
    subprocess.Popen.__init__ = init


def _named(name):
    var = "OPENPMR_TEST_" + re.sub(r"\W", "_", name).upper()
    path = os.environ.get(var, "")
    if not path:
        raise _refused("%s names no stand-in: the real %s is never run" % (var, name))
    if not os.path.isabs(path) or not os.path.isfile(path) or not os.access(path, os.X_OK):
        raise _refused("the stand-in %s (%s) is not there: the real %s is never run" % (path, var, name))
    return path


def exe(name):
    """The full path of a probe program (openocd, a J-Link tool, adb), or None when it isn't installed."""
    if not in_test():
        return shutil.which(name)
    path = _named(name)
    try:
        with open(path, "rb") as f:
            head = f.read(4096)
    except OSError as e:
        raise _refused("the stand-in %s can't be read (%s)" % (path, e.strerror))
    if name in DUMMY_ADAPTER and re.fullmatch(DUMMY_ADAPTER[name], head):
        return path
    mark = STANDIN_MARK.get(name, b"#!")
    # what is left once the stand-in and the script's own path are taken out must not name the program again
    rest = re.sub(rb"\S*" + re.escape(mark), b"", head).replace(path.encode(), b"")
    if not head.startswith(b"#!") or mark not in head or (name in STANDIN_MARK and name.encode() in rest):
        raise _refused("%s is not a stand-in for %s" % (path, name))
    return path


def fake(name):
    """The name for a test's own fake runner: a path that can't exist, so one that passes it on starts nothing."""
    return "/dev/null/" + name


def port(path):
    """The serial port's path to open; in a test only a pty (/dev/pts/N), links followed: what comes back is
    the pty itself, so a link pointed elsewhere after this look isn't followed again."""
    if not in_test():
        return path
    real = os.path.realpath(path)
    if not re.fullmatch(r"/dev/pts/\d+", real):
        raise _refused("%s is not a pty: a real port is never opened" % path)
    return real


def rigctl(path):
    """The rigctl to run on the port `path`; in a test only the one OPENPMR_TEST_RIGCTL names, on a pty."""
    port(path)
    return _named("rigctl") if in_test() else "rigctl"
