#!/usr/bin/env python3
"""One lock for the radio: every program that talks to it holds this for its whole run.

The lock is an exclusive flock on ${XDG_STATE_HOME:-~/.local/state}/openpmr/radio.lock
(OPENPMR_RADIO_LOCK names another file; the tests use their own). The holder writes one
line into it, "pid N since T: command", so a second run that finds it busy names the
holder. A second run waits up to OPENPMR_RADIO_LOCK_WAIT seconds (default 60), then
refuses. The kernel drops the lock when the holder and every child it passed the lock's
descriptor to have exited, kill -9 included, so a stale line never blocks a run.

A nested call (run.py running one of its own rows, rx-trial.py running run.py, a command
under "radiolock.py run") does not wait on its own run: when the lock is busy and the
holder the line names is this process or one of its ancestors, the call goes ahead
under the lock already held. Children started with pass_fds=fds() hold the lock too,
so an openocd left running after its parent died still keeps the radio busy.

The process-pattern check (pgrep) the device docs show is only a pacing hint now.

  python3 -I tools/radiolock.py status          who holds the lock, or "free"
  python3 -I tools/radiolock.py run -- CMD ...  run CMD (rigctl, rigctld, a script) under the lock
"""
import contextlib
import fcntl
import os
import subprocess
import sys
import time

ENV_PATH = "OPENPMR_RADIO_LOCK"
ENV_WAIT = "OPENPMR_RADIO_LOCK_WAIT"
ENV_HOLDER = "OPENPMR_RADIO_LOCK_PID"      # set for children: the pid that holds the lock
DEFAULT_WAIT = 60.0
POLL = 0.25

_fd = None                                 # this process's held descriptor, for fds()


class Busy(Exception):
    """The radio's lock stayed busy for the whole wait."""


def lock_path():
    p = os.environ.get(ENV_PATH)
    if p:
        return p
    state = os.environ.get("XDG_STATE_HOME") or os.path.join(os.path.expanduser("~"), ".local", "state")
    return os.path.join(state, "openpmr", "radio.lock")


def wait_s():
    try:
        return max(0.0, float(os.environ.get(ENV_WAIT, DEFAULT_WAIT)))
    except ValueError:
        return DEFAULT_WAIT


def holder_line(path=None):
    """The holder's line, or "" when there is none."""
    try:
        with open(path or lock_path()) as f:
            return f.readline().strip()
    except OSError:
        return ""


def holder_pid(line):
    parts = line.split()
    if len(parts) >= 2 and parts[0] == "pid" and parts[1].isdigit():
        return int(parts[1])
    return None


def lineage(pid=None):
    """This process and its ancestors, from /proc."""
    pid = os.getpid() if pid is None else pid
    seen = []
    while pid and pid not in seen:
        seen.append(pid)
        try:
            with open("/proc/%d/stat" % pid) as f:
                stat = f.read()
        except OSError:
            break
        pid = int(stat.rsplit(")", 1)[1].split()[1])
    return seen


def fds():
    """The lock's descriptor, for a child's pass_fds, while this process holds it."""
    return (_fd,) if _fd is not None else ()


def _try(fd):
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return True
    except BlockingIOError:
        return False


@contextlib.contextmanager
def hold(what=None, wait=None):
    """Hold the radio's lock for the block; raises Busy, naming the holder, after the wait."""
    global _fd
    path = lock_path()
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    what = what or " ".join([os.path.basename(sys.argv[0])] + sys.argv[1:])
    wait = wait_s() if wait is None else wait
    fd = os.open(path, os.O_RDWR | os.O_CREAT | os.O_CLOEXEC, 0o644)
    end = time.monotonic() + wait
    try:
        while not _try(fd):
            line = holder_line(path)
            if holder_pid(line) in lineage():
                os.close(fd)               # nested: the run this call belongs to holds it
                fd = None
                yield "nested"
                return
            if time.monotonic() >= end:
                raise Busy("the radio is busy: %s (lock %s; waited %g s)"
                           % (line or "holder not named", path, wait))
            time.sleep(POLL)
        stamp = time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime())
        os.ftruncate(fd, 0)
        os.pwrite(fd, ("pid %d since %s: %s\n" % (os.getpid(), stamp, what[:300])).encode(), 0)
        prev_fd, prev_env = _fd, os.environ.get(ENV_HOLDER)
        _fd = fd
        os.environ[ENV_HOLDER] = str(os.getpid())
        try:
            yield "held"
        finally:
            _fd = prev_fd
            if prev_env is None:
                os.environ.pop(ENV_HOLDER, None)
            else:
                os.environ[ENV_HOLDER] = prev_env
            os.ftruncate(fd, 0)            # no stale line for a later run to take as its parent's
    finally:
        if fd is not None:
            os.close(fd)                   # never LOCK_UN: a child given the descriptor keeps it


def main(argv=None):
    av = sys.argv[1:] if argv is None else argv
    if av[:1] == ["status"]:
        line = holder_line()
        fd = os.open(lock_path(), os.O_RDWR | os.O_CREAT | os.O_CLOEXEC, 0o644) \
            if os.path.isdir(os.path.dirname(lock_path())) else None
        free = fd is None or _try(fd)
        if fd is not None:
            os.close(fd)
        print("free" if free else "held: %s" % (line or "holder not named"))
        return 0 if free else 1
    if av[:1] == ["run"]:
        cmd = av[2:] if av[1:2] == ["--"] else av[1:]
        if not cmd:
            print("usage: radiolock.py run -- CMD ...", file=sys.stderr)
            return 2
        try:
            with hold(" ".join(cmd)):
                return subprocess.call(cmd, pass_fds=fds())
        except Busy as e:
            print("refused: %s" % e, file=sys.stderr)
            return 2
    print(__doc__.strip().splitlines()[-2].strip() + "\n" + __doc__.strip().splitlines()[-1].strip(),
          file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
